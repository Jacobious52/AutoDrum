// Decision tests use analytic envelopes. Integration tests below pass
// samples through the real pick detector, clock, scheduler and hit path.
#include "Jam.hpp"
#include <cassert>
#include <cstdio>

using namespace ad;
namespace {
struct Example {
    unsigned mask;
    double sustain, bass;
    int bpm, target;
};

constexpr Example cases[] = {
    {15, .25, .30, 125, Metalcore}, {1, .23, .35, 108, Breakdown},
    {5, .21, .40, 184, Thrash}, {15, .26, .40, 180, Blast},
    {11, .42, .42, 105, Groove}, {5, .31, .37, 150, British},
    {13, .24, .32, 138, Gallop}, {7, .24, .32, 138, ReverseGallop},
    {5, .53, .12, 122, Rock}, {1, .51, .28, 104, HardRock},
    {5, .50, .19, 183, Punk}, {4, .26, .12, 125, NewWave},
    {11, .25, .14, 96, Funk}, {4, .28, .12, 94, Reggae},
    {9, .27, .31, 110, Shuffle},
};

struct Player {
    AutoStyle ear;
    int range, end = 0, style = Groove;
    int forecast = -1;
    double drift = 0;
    void play(Example riff, int bars = 1, bool lead = false, float level = .15f) {
        while (bars--) {
            for (int beat = 0; beat < 4; ++beat, ++end) {
                if (beat == 3) forecast = ear.forecast(end + 1, riff.bpm, range, .01, lead, style);
                for (int i = 0; i < 4; ++i) {
                    if (!(riff.mask & (1 << i))) continue;
                    double pos = riff.target == Shuffle && i == 3 ? 8./3 : i;
                    double time = 4 * end + pos;
                    ear.attack(time * (1 + drift) + .037 * std::sin(time));
                }
                for (int i = 0; i < 100; ++i) {
                    float x = i < riff.sustain * 100 ? level : 0;
                    ear.sample(end, x, x*x*riff.bass, x*x, lead);
                }
            }
            style = ear.downbeat(end, riff.bpm, range, .01, lead, style);
            assert(AutoStyle::allowed(style, range));
        }
    }
};

void decisions() {
    for (auto riff : cases) {
        for (int range : {ADHeavyRock, ADAllStyles, ADMetalOnly}) {
            Player p{{}, range};
            p.play(riff);
            if (riff.target == Blast || riff.target == Thrash)
                assert(p.style == Groove);
            p.play(riff);
            if (AutoStyle::allowed(riff.target, range)) {
                if (p.style != riff.target)
                    fprintf(stderr, "Range %d expected %d, got %d\n", range, riff.target, p.style);
                assert(p.style == riff.target && p.ear.reason() != ADListening);
            }
            int settled = p.style;
            p.play(riff, 5, false, .044f);
            assert(p.style == settled);
        }
    }
    assert(!AutoStyle::allowed(Chugs, ADAllStyles));
    assert(!AutoStyle::allowed(Rock, ADMetalOnly));
    assert(!AutoStyle::allowed(Funk, ADHeavyRock));
    assert(AutoStyle::allowed(Punk, ADHeavyRock));
    for (double drift : {-.012, 0., .012}) {
        Player p{{}, ADHeavyRock};
        p.drift = drift;
        p.play(cases[6], 3);
        assert(p.style == Gallop);
        p.play(cases[7], 3);
        assert(p.style == ReverseGallop);
        p.play(cases[6], 3);
        assert(p.style == Gallop);
    }
    Player p{{}, ADHeavyRock};
    p.play(cases[4], 4);
    assert(p.style == Groove);
    p.play(cases[2]); // a burst of fast eighths
    assert(p.style == Groove);
    p.play(cases[4]);
    p.play(cases[3], 3, true);
    p.play({0, 0, 0, 120, -1}, 2);
    assert(p.style == Groove && p.forecast == -1);
    p.play(cases[6]);
    assert(p.style == Gallop && p.forecast == Gallop);
    p.play(cases[4], 3, true);
    assert(p.style == Gallop);
    puts("Auto style reached all 15 grooves, respected all ranges, rests, solos and small timing differences.");
}

void openings() {
    for (double bpm : {79., 90., 104.}) {
        for (int longAt : {0, 2}) {
            double times[8]{};
            for (int i = 1; i < 8; ++i)
                times[i] = times[i-1] + ((i-1)%3 == longAt ? 30 : 15) / bpm;
            assert(AutoStyle::openingTempo(times, 6, 2*bpm, ADHeavyRock) == bpm);
            times[2] += .060;
            assert(AutoStyle::openingTempo(times, 6, 2*bpm, ADHeavyRock) == 2*bpm);
        }
        double swing[6]{};
        for (int i = 1; i < 6; ++i) swing[i] = swing[i-1] + (i%2 ? 40 : 20) / bpm;
        assert(AutoStyle::openingTempo(swing, 6, 1.5*bpm, ADAllStyles) == bpm);
        assert(AutoStyle::openingTempo(swing, 6, 1.5*bpm, ADHeavyRock) == 1.5*bpm);
    }
}

struct Render : Observer {
    ADParams p = defaults;
    Jam jam;
    std::vector<Hit> hits;
    int rate;
    int64_t first = -1;
    explicit Render(int sr, bool preview = false) : rate(sr) {
        p.autoStyle = ADHeavyRock;
        p.style = Chugs; // parked manual choice must not suppress the clock
        p.sectionMode = 4;
        p.chorusStyle = Thrash;
        p.humanize = p.fills = 0;
        p.bpm = 120;
        p.tempoMode = FixedTempo;
        p.monitor = p.metronome = 0;
        jam.reset(sr, nullptr, this, preview);
        jam.set(p);
    }
    void note(Hit h) override { hits.push_back(h); }
    void step(float x) {
        int style = jam.view.style, bar = jam.view.bar;
        float l, r, dl, dr;
        jam.render(x, l, r, dl, dr);
        if (p.autoStyle) {
            assert(jam.view.section == 0 && jam.view.style != Chugs);
            if (jam.view.style != style && jam.view.phase != Learning)
                assert(bar != jam.view.bar && jam.view.beat == 0);
        }
        // This fixture plays two complete bars of click before entry.
        // The bar stays on the click even if the detector needs a few
        // frames to recognize the attack.
        if (jam.view.phase == Fixed && first == -1)
            first = p.metronome ? 4LL * rate : jam.clock() - 1;
        if (first >= 0 && jam.view.phase == Fixed && bar != jam.view.bar) {
            auto expected = first + (jam.view.bar - 1) * 2LL * rate;
            if (p.metronome && jam.view.bar == 1)
                assert(jam.clock() - 1 >= expected && jam.clock() - 1 - expected < rate * .005);
            else
                assert(std::abs(jam.clock() - 1 - expected) <= 1);
        }
    }
    void play(int bars, unsigned mask) {
        for (int i = 0; i < 16 * bars; ++i) {
            int count = (i+1)*rate/8 - i*rate/8;
            for (int j = 0; j < count; ++j) {
                if (!(mask & (1u << (i % 4)))) { step(0); continue; }
                double t = double(j) / rate, a = 2 * M_PI * 74 * t;
                step(.16 * ((std::sin(a) + .3 * std::sin(3*a)) * std::exp(-34*t) +
                      .41 * std::cos(2*M_PI*2201*t) * std::exp(-350*t)));
            }
        }
    }
    void set() {
        jam.set(p);
        if (jam.view.phase == Waiting) first = -1;
    }
};
void playback(int sr) {
    for (int pedal : {Smart, Band, Follow, Sixteenths}) {
        Render r(sr);
        r.p.pedal = pedal;
        r.set();
        r.play(3, 13);
        assert(r.jam.view.style == Gallop && r.jam.view.styleReason == ADForward);
        r.p.holdStyle = 1;
        r.set();
        r.play(3, 7);
        assert(r.jam.view.style == Gallop && r.jam.view.nextStyle < 0);
        r.p.holdStyle = 0;
        r.p.energy = .96;
        r.set();
        r.play(2, 7);
        assert(r.jam.view.style == ReverseGallop);
        r.play(2, 0);
        assert(r.jam.view.style == ReverseGallop && r.jam.view.bpm == 120);
        r.play(2, 13);
        assert(r.jam.view.style == Gallop);
        int snares = 0;
        for (auto h : r.hits) {
            if (h.drum != Snare || h.velocity < 70) continue;
            assert(std::abs(h.frame - (r.first + sr/2 + snares * sr)) <= 1);
            ++snares;
        }
        assert(snares == 24);
        r.p.autoStyle = ADManual;
        r.p.style = Rock;
        r.p.sectionMode = 0;
        r.set();
        assert(r.jam.view.style == Gallop && r.jam.view.nextStyle == -1);
        r.play(1, 7);
        assert(r.jam.view.style == Rock);
        r.p.autoStyle = ADMetalOnly;
        r.set();
        r.play(1, 0);
        assert(r.jam.view.style == Groove);
        r.play(2, 7);
        assert(r.jam.view.style == ReverseGallop);
        r.jam.rearm();
        assert(r.jam.view.style == Groove && r.jam.view.styleReason == ADListening);
        assert(r.jam.view.phase == Waiting && !r.jam.view.bpm && r.jam.view.nextStyle == -1);
    }
    Render preview(sr, true);
    preview.play(4, 13);
    assert(preview.jam.view.style == Groove && preview.jam.view.styleReason == ADListening);
    // The saved verse can itself be Groove while a different chorus is
    // playing. Switching Preview to Auto must leave that chorus.
    preview.p.autoStyle = ADManual;
    preview.p.style = Groove;
    preview.set();
    preview.play(5, 0);
    assert(preview.jam.view.style == Thrash && preview.jam.view.section == 2);
    preview.p.autoStyle = ADHeavyRock;
    preview.set();
    preview.play(1, 0);
    assert(preview.jam.view.style == Groove && preview.jam.view.section == 0);
    Render count(sr);
    count.p.metronome = 1;
    count.set();
    count.play(2, 0);
    assert(count.hits.empty() && count.jam.view.phase == CountingIn);
    count.play(3, 7);
    assert(count.jam.view.style == ReverseGallop);
    printf("Auto style at %d Hz preserved the clock and snare through holds, rests, overrides and count-in.\n", sr);
}
} // namespace

int main() {
    decisions();
    openings();
    for (int sr : {44100, 48000, 96000}) playback(sr);
}
