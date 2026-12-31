#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace ad {
// The sixteenth grid alone can "explain" a loose riff by making the
// subdivision ever shorter. Check whether the *sound* of the guitar
// actually repeats a bar later. Only runs while looking for a pulse.
class Opening {
    // One point every 10 ms. Keep both the body of a note and its pick
    // noise. Fourth roots compress the dynamic range without a gain knob.
    struct Envelope { double body = 0, edge = 0; };
    struct Moments {
        double x = 0, y = 0, xx = 0, yy = 0, xy = 0;
        void add(double a, double b) {
            x += a;
            y += b;
            xx += a * a;
            yy += b * b;
            xy += a * b;
        }
        double correlation(double n) const {
            double var = std::max(0., n * xx - x * x) * std::max(0., n * yy - y * y);
            return (n * xy - x * y) / std::sqrt(var + 1.e-18);
        }
    };
    // Bars at 75–220 BPM. Accumulate correlations incrementally, never
    // scan a buffer of audio on the frame that fires a kick.
    static constexpr int minLag = 109, maxLag = 320;
    struct Pair { Moments body, edge; };
    std::array<Pair, maxLag - minLag + 1> lag{};
    std::array<Envelope, maxLag + 1> ring{};
    int size = 0, frames = 0;
    double last = 0, absolute = 0, energy = 0;
    int samples = 0;
    Envelope power;

    double repeat(int distance) const {
        int n = size - distance;
        if (n < 44 || distance < minLag || distance > maxLag)
            return 0;
        auto &p = lag[distance - minLag];
        double similarity = (p.body.correlation(n) + p.edge.correlation(n)) * .5;
        return std::max(0., similarity) * std::min(1., std::sqrt(n / 120.));
    }

    // A noisy pick can share a slot with another pick. It should cost
    // one vote, not disqualify an otherwise convincing slower pulse.
    static double fit(const double *at, int count, double hz) {
        double first = 0, gaps = 0, pairs[6]{};
        auto closeness = [](double x) { return 1 - 4 * std::abs(x - std::round(x)); };
        for (int i = 1; i < count; ++i) {
            first += closeness((at[i] - at[0]) * hz);
            int gap = int((at[i] - at[i - 1]) * hz + .5);
            gaps += gap == 1 ? 1.08 : gap == 2 ? 1. : gap == 4 ? .85 :
                    gap == 3 || gap == 6 ? .52 : gap == 0 ? -.5 : .25;
            for (int j = 1; j <= std::min(i, 6); ++j)
                pairs[j - 1] += closeness((at[i] - at[i - j]) * hz);
        }
        double near = 0;
        for (int j = 1; j <= 6; ++j)
            near += pairs[j - 1] / (count - j);
        return .70 * near / 6 + .28 * (first + 1) / count + .43 * gaps / (count - 1);
    }

  public:
    // Carry the resolution of a loose opening into the tempo follower.
    // Otherwise every delayed eighth note can be mistaken for a sixteenth.
    static int division(const double *at, int count, double bpm) {
        return count >= 10 && fit(at, count, bpm / 30.) > fit(at, count, bpm / 15.) ? 2 : 1;
    }

    // A line of short, separated strokes is likelier to be a subdivision
    // than a string of very fast quarter notes. Independent of input gain.
    bool detached() const {
        return energy > 0 && absolute * absolute < .35 * samples * energy;
    }

    void sample(double x, double rate) {
        if (size >= 640)
            return;
        ++samples;
        absolute += std::abs(x);
        energy += x * x;
        power.body += x * x;
        power.edge += (x - last) * (x - last);
        last = x;
        if (++frames * 100 < rate)
            return;
        Envelope e{std::sqrt(std::sqrt(power.body)), std::sqrt(std::sqrt(power.edge))};
        for (int d = minLag; d <= std::min(size, maxLag); ++d) {
            auto &a = ring[(size - d) % ring.size()];
            auto &p = lag[d - minLag];
            p.body.add(a.body, e.body);
            p.edge.add(a.edge, e.edge);
        }
        ring[size++ % ring.size()] = e;
        frames = 0;
        power = {};
    }

    // Resolve the ambiguous starts at whole-BPM precision. A note can
    // arrive early or late without shifting the bar's point of origin.
    double resolve(const double *at, int count, double hint, bool halfTime) const {
        if (count < 8)
            return 0;
        double span = at[count - 1] - at[0];
        if (span < 2.1 && count < 22)
            return 0;
        std::array<double, 221> scores{};
        int best = 75;
        double evidence = 0;
        for (int bpm = 75; bpm <= 220; ++bpm) {
            double picks = std::max(fit(at, count, bpm / 15.), fit(at, count, bpm / 30.) + .05);
            double prior = .07 * std::min(.4, std::abs(std::log2(bpm / hint)));
            // Straight eighths and sixteenths can be identical at two
            // octaves. Do not reward the faster alias for fitting noise.
            if (!halfTime)
                prior += .16 * std::clamp((bpm - 160.) / 45, 0., 1.);
            double bar = 24000. / bpm;
            int d = int(bar);
            double match = std::lerp(repeat(d), repeat(d + 1), bar - d);
            scores[bpm] = picks - prior + .87 * match;
            if (bpm == 75 || scores[bpm] > scores[best]) {
                best = bpm;
                evidence = picks;
            }
        }
        double other = -1;
        for (int bpm = 75; bpm <= 220; ++bpm)
            if (std::abs(bpm - best) > .065 * best)
                other = std::max(other, scores[bpm]);
        // A second interpretation at half speed is possible from 150 up.
        // Give the longer bar a chance to repeat before choosing the
        // fast one, unless the attacks and the envelope both agree.
        const double beats = span * best / 60;
        const int center = int(std::round(24000. / best));
        if (!halfTime && best >= 150 && beats < 10 && count < 24 &&
            (evidence < .80 || repeat(center) < .70))
            return 0;
        if (beats >= 6 && evidence > .78 && scores[best] - other > .20 && scores[best] > 1.12)
            return best;
        // A syncopated start needs most of two bars. Allow the strongest
        // whole-bar repetition to refine a slightly rushed or dragged run.
        const bool established = best >= 150 && beats >= 10 && (count >= 15 || evidence >= .80);
        if (!established && span < 5.4 && count < 26 &&
            (span < 3.5 || beats < 7 || scores[best] - other < .08))
            return 0;
        int peak = center;
        for (int d = center - center / 25; d <= center + center / 25; ++d)
            if (repeat(d) > repeat(peak))
                peak = d;
        if (repeat(peak) >= .47)
            return std::round(24000. / peak);
        return best;
    }
};
} // namespace ad
