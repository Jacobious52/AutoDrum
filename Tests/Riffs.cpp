// Exercise the onset detector with ringing overtones and a moving pick level.
// These are generated test signals. No guitar recordings are required.
#include "Jam.hpp"
#include <random>
#include <cstdio>
#include <cassert>
using namespace ad;

// Re-picking a power chord before the previous one dies away can change
// the harmonics without a jump in volume. A volume-only gate misses this.
static double chord(double t, double hz) {
    const double w = 2 * M_PI * hz * t;
    return std::sin(w) + .63 * std::sin(1.5 * w) + .27 * std::sin(3 * w) +
           .16 * std::sin(10 * w) + .075 * std::sin(18 * w);
}

static void overlappingChords(int sr) {
    int matched = 0, extra = 0;
    for (double level : {.04, .06, .12}) {
        for (double fade : {.005, .010, .020}) {
            Detector detector;
            detector.reset(sr);
            int last = -1;
            for (int i = 0; i < sr * 6; ++i) {
                const double now = double(i) / sr;
                double x = 0;
                for (int j = 0; j < 12; ++j) {
                    const double t = now - .1 - j * .44;
                    if (t < 0 || t >= .44 + fade)
                        continue;
                    const double env = clamp(t / fade, 0., 1.) - clamp((t - .44) / fade, 0., 1.);
                    x += level * env * (1 + .25 * std::exp(-t * 25)) * chord(t, j % 2 ? 65.41 : 110);
                }
                if (detector.tick(x, .01f) <= 0)
                    continue;
                int slot = int(std::lround((now - .1) / .44));
                const double delay = now - .1 - slot * .44;
                if (slot >= 0 && slot < 12 && slot != last && delay >= 0 && delay < .040) {
                    ++matched;
                    last = slot;
                } else
                    ++extra;
            }
        }
    }
    printf("%d Hz overlapping chords: %d/108 within 40 ms, %d extra\n", sr, matched, extra);
    assert(matched >= 90 && extra <= 2);
}

static void tempo() {
    std::mt19937 rng(12);
    std::normal_distribution<double> jitter(0, .004);
    int passed = 0, total = 0;
    for (int pattern : {0x1111, 0x5555, 0xffff, 0xdddd, 0x250d, 0x5101, 0x4949}) {
        for (int bpm : {85, 96, 110, 120, 130, 140, 148, 160, 180, 200, 215}) {
            Tracker tracker;
            double x = 0;
            for (int i = 0; i < 64; i++) {
                if (!(pattern & (1 << (i % 16)))) continue;
                tracker.remember(i * 15. / bpm + jitter(rng));
                if (!x) x = tracker.acquire(140).tempo;
            }
            if (std::min({std::abs(x - bpm), std::abs(2 * x - bpm), std::abs(x * .5 - bpm)}) <= 3)
                ++passed;
            ++total;
        }
    }
    printf("Jittered pulse matches (±3 BPM including half/double): %d/%d\n", passed, total);
    assert(passed >= total - 3);
}
int main() {
    tempo();
    for (int sr : {44100, 48000, 96000})
        overlappingChords(sr);
    int total = 0, matched = 0, extra = 0;
    for (int h : {0, 1, 2, 3})
        for (int freq : {48, 82, 123, 220}) {
            int N = 45, sr = 48000;
            double dt = h == 0 ? .125 : h == 1 ? .0833 : h == 2 ? .175 : .23;
            Detector detector;
            detector.reset(sr);
            std::mt19937 rng(152);
            std::normal_distribution<float> noise;
            int tp = 0, fp = 0;
            float level = 0;
            double last = 0;
            for (int j = 0; j < N; ++j) {
                level = .12 * (.3 + (rng() % 100) * .007);
                double f = freq * (1.0 + (rng() % 5) * .13);
                for (int i = 0; i < sr * dt; i++) {
                    double t = i / double(sr);
                    double x = 0;
                    for (int harmonic = 1; harmonic < 15; harmonic++) {
                        x += sin(harmonic * 2 * M_PI * (f + (harmonic * .012)) * t + .1 * harmonic) *
                             exp(-t * ((h <= 1 ? 26 : 3) + harmonic * (h == 3 ? .35 : 2.4))) / harmonic;
                    }
                    double blend = std::min(1., t / .003);
                    double next = level * (x + .18 * noise(rng) * exp(-t * 650));
                    last = (1 - blend) * last + blend * next;
                    float signal = last + noise(rng) * .0002;
                    if (detector.tick(signal, .01) > 0) {
                        if (t < .011)
                            tp++;
                        else
                            fp++;
                    }
                }
            }
            total += N;
            matched += tp;
            extra += fp;
        }
    printf("Harmonic-rich attacks within 11 ms: %d/%d, %d late or extra\n", matched, total, extra);
    assert(matched >= total * .95 && extra <= 6);
}
