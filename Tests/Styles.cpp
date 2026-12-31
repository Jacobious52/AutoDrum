// Sample-level event tests. The same Jam and input detector run in the live app.
#include "Jam.hpp"
#include "Patterns.hpp"
#include <cassert>
#include <cstdio>
#include <set>
using namespace ad;

namespace {
struct Run : Observer {
    Jam jam;
    ADParams p = defaults;
    int rate;
    double beat;
    struct Bar { int64_t frame; int style, section; };
    std::vector<Bar> bars;
    std::vector<Hit> hits;
    explicit Run(int style, bool preview = false, int sr = 48000, float bpm = 120)
        : rate(sr), beat(60. * rate / bpm) {
        p.monitor = p.metronome = 0;
        p.tempoMode = FixedTempo;
        p.humanize = p.fills = 0;
        p.bpm = bpm;
        p.style = style;
        p.pedal = Band;
        jam.reset(rate, nullptr, this, preview);
        jam.set(p);
    }
    void note(Hit h) override { hits.push_back(h); }
    void tick(float x = 0) {
        const auto frame = jam.clock();
        const int bar = jam.view.bar;
        float l, r, dl, dr;
        jam.render(x, l, r, dl, dr);
        if (jam.view.bar != bar && jam.view.phase != CountingIn)
            bars.push_back({frame, jam.view.style, jam.view.section});
    }
    void until(double n) {
        const auto target = std::llround(n * beat);
        while (jam.clock() < target) tick();
    }
    void play(int n, float level = .14, int strokes = 8, double decay = 29, double hz = 73,
              unsigned mask = 0xffff) {
        const int length = int(std::round(beat * 4 / strokes));
        for (int i = 0; i < n * strokes; ++i) {
            const double frequency = hz > 200 ? hz + (i * 31) % 137 : hz;
            for (int j = 0; j < length; ++j) {
                if (!(mask & (1u << (i % 16)))) {
                    tick();
                    continue;
                }
                double t = double(j) / rate;
                double w = 2 * M_PI * frequency * t;
                double x = (std::sin(w) + .29 * std::sin(2*w) + .17 * std::sin(4*w)) * std::exp(-t * decay)
                         + .38 * std::cos(2 * M_PI * 1733 * t) * std::exp(-410*t);
                tick(level * x * std::min(1., (length - j) / (.005 * rate)));
            }
        }
    }
    bool has(int drum, double beats, int minVelocity = 0) const {
        double t = bars.front().frame + beats * beat;
        return std::any_of(hits.begin(), hits.end(), [=](auto h) {
            return h.drum == drum && h.velocity >= minVelocity && std::abs(t - h.frame) <= 1.2;
        });
    }
    void clock() const {
        assert(!bars.empty());
        for (size_t i=0; i<bars.size(); ++i)
            assert(std::abs(bars[i].frame - bars[0].frame - i * beat * 4) < 1.2);
    }
};

void scores() {
    assert(adKickPattern(-1) == 0 && adKickPattern(StyleCount) == 0);
    assert(adKickPattern(Gallop) == 0xdddd && adKickPattern(ReverseGallop) == 0x7777);
    assert(adKickPattern(NewWave) == 0x1111 && adKickPattern(Reggae) == 0x0100);
    for (int style = 0; style < StyleCount; ++style) {
        for (int sr : {44100, 48000, 96000}) {
            Run run(style, true, sr, 139);
            run.until(16);
            run.clock();
            assert(run.bars.size() == 4);
            const int div = style == Shuffle ? 3 : 4;
            int kicks = 0;
            for (auto h : run.hits) {
                double pulse = h.frame / run.beat * div;
                assert(std::abs(pulse - std::round(pulse)) * run.beat / div < 1.1);
                if (h.drum == Kick) ++kicks;
                if (style == Chugs) assert(h.drum == Kick);
            }
            for (int i=0; i<16*div; ++i) {
                int pos = i % (4*div), bar = i / (4*div);
                bool foot = patterns::foot(style, pos, bar, false);
                assert(run.has(Kick, i / double(div)) == foot);
                kicks -= int(foot);
                if (style >= British) {
                    bool snare = style == Reggae ? pos == 8 : pos == div || pos == 3 * div;
                    assert(run.has(Snare, i / double(div), 70) == snare);
                }
            }
            assert(kicks == 0);
            if (style == Shuffle) {
                assert(run.has(Ride, 2./3) && !run.has(Ride, .5));
                assert(run.has(Kick, 1 + 2./3));
            }
            if (style == Funk) assert(run.has(Hat, .25) && run.has(Snare, .75));
            if (style == NewWave) assert(run.has(Open, .5));
        }
    }
    puts("All 16 preview scores, kick maps, backbeats and triplet placements passed at three rates.");
}

void live() {
    for (int style = British; style < StyleCount; ++style) {
        Run a(style);
        a.play(1, .14, 16);
        a.until(12);
        a.clock();
        assert(a.jam.view.picks >= 15 && a.bars.size() == 3);
        // Band uses only the arranged part even under a wall of chugs.
        const int div = style == Shuffle ? 3 : 4;
        int expected = 0;
        for (int i=0; i<12*div; ++i) {
            bool foot = patterns::foot(style, i % (4*div), i/(4*div), false);
            expected += int(foot);
            assert(a.has(Kick, i / double(div)) == foot);
        }
        assert(a.jam.view.hits[Kick] == unsigned(expected));
        Run b(style);
        b.p.pedal = Follow;
        b.jam.set(b.p);
        b.play(1, .14, 16);
        b.until(8);
        assert(b.jam.view.hits[Kick] == b.jam.view.picks && b.jam.view.picks >= 15);
        Run c(style);
        c.p.pedal = Sixteenths;
        c.jam.set(c.p);
        c.play(1);
        c.until(8);
        assert(c.jam.view.hits[Kick] == 32);
        Run d(style);
        d.p.pedal = Smart;
        d.jam.set(d.p);
        d.play(1, .14, 16);
        d.play(2, .18, 16, 1.6, 320);
        assert(d.jam.view.lead);
        d.play(1, .14, 16);
        assert(!d.jam.view.lead);
        d.clock();
        if (style >= Rock) assert(d.jam.view.hits[Kick] < 36);
        if (style < Rock) assert(d.jam.view.hits[Kick] >= 30);
    }
    puts("Follow, Smart, 16ths and Band passed for all ten additions across rhythm, lead and rests.");
}

void switching() {
    Run a(Rock);
    a.play(1);
    a.p.style = Thrash;
    a.jam.set(a.p);
    a.p.style = Gallop;
    a.jam.set(a.p);
    a.p.energy = .93f;
    a.jam.set(a.p);
    assert(a.jam.view.style == Rock);
    a.until(5);
    assert(a.jam.view.style == Gallop);
    a.p.style = Reggae;
    a.jam.set(a.p);
    a.p.style = Gallop;
    a.jam.set(a.p);
    a.until(9);
    assert(a.jam.view.style == Gallop);
    a.p.style = Shuffle;
    a.jam.set(a.p);
    a.until(13);
    assert(a.jam.view.style == Shuffle);
    assert(a.has(Ride, 12 + 2./3));
    a.clock();
    a.p.style = Chugs;
    a.jam.set(a.p);
    assert(a.jam.view.phase == Waiting && a.jam.view.style == Chugs);
    // Five count-in bars must not advance the new pattern or verse.
    Run b(Rock);
    b.p.metronome = 1;
    b.p.sectionMode = 4;
    b.p.chorusStyle = British;
    b.jam.set(b.p);
    b.until(18);
    b.p.style = Shuffle;
    b.jam.set(b.p);
    b.until(20);
    b.play(1);
    assert(b.jam.view.section == 1 && b.jam.view.style == Shuffle);
    assert(b.jam.view.sectionBars == 1);
    Run swing(Shuffle, true, 48000, 60);
    swing.until(.56);
    swing.p.bpm = 180;
    swing.jam.set(swing.p);
    swing.until(.70);
    assert(swing.has(Ride, .56 + (2./3 - .56) / 3));
    assert(!swing.has(Ride, 2./3));
    puts("Last selection wins, cancellation, grid changes and a five-bar count-in passed.");
}

void boundaries() {
    // The detector runs just before the sequencer for each sample. A pick
    // on a change of section belongs to the incoming kick part.
    for (int offset : {-960, 0, 960}) {
        Run a(Gallop);
        a.p.pedal = Smart;
        a.p.sectionMode = 4;
        a.p.chorusStyle = Reggae;
        a.jam.set(a.p);
        a.play(3);
        a.until(16 + offset / a.beat);
        a.play(4);
        a.play(1);
        a.clock();
        assert(a.bars[4].style == Reggae && a.bars[8].style == Gallop);
        int returnKicks = 0;
        for (auto h : a.hits) {
            if (h.drum != Kick) continue;
            const double t = (h.frame - a.bars.front().frame) / a.beat;
            assert(std::abs(t - 16) > .12);
            if (std::abs(t - 32) < .12) ++returnKicks;
        }
        assert(returnKicks == 1);
    }
    // A strum near a slow foot pulse must not create a flam with the
    // arranged hit. The first shuffle pickup arrives on the last triplet.
    for (int style : {Rock, Shuffle}) {
        Run a(style, false, 48000, 45);
        a.p.pedal = Smart;
        a.jam.set(a.p);
        a.play(1, .15, 4);
        a.until(8 - .105 * a.rate / a.beat);
        a.play(1, .16, 4);
        int count = 0;
        for (auto h : a.hits)
            if (h.drum == Kick && std::abs(h.frame - a.bars.front().frame - 8 * a.beat) < .14 * a.rate)
                ++count;
        assert(count == 1);
    }
    puts("Early and late strums across a one-drop transition and slow shuffle passed.");
}

void fills() {
    for (int style = 0; style < StyleCount; ++style) {
        if (style == Chugs) continue;
        Run a(style, true);
        a.until(1);
        a.jam.cueFill();
        assert(a.jam.view.fillQueued);
        a.jam.cueFill();
        assert(!a.jam.view.fillQueued);
        a.jam.cueFill();
        a.until(4.5);
        assert(!a.jam.view.fillQueued);
        assert(a.has(Crash,4) || a.has(China,4));
        bool tom = false;
        for (auto h : a.hits)
            if (h.frame > 3*a.beat && h.frame < 4*a.beat && h.drum >= High && h.drum <= Floor)
                tom = true;
        assert(tom);
        if (style >= British && style != Reggae)
            assert(a.has(Snare, 3, 70));
        a.until(7.5);
        a.jam.cueFill();
        a.until(8.1);
        assert(a.jam.view.fillQueued);
        a.until(11.9);
        assert(!a.jam.view.fillQueued);
        a.clock();
    }
    puts("One-shot fills, late requests, cancellation and the downbeat after a fill passed.");
}

void lockedSections() {
    // Even chugs 221 ms apart. Learn the tempo from the signal, change
    // parts twice with a full bar of silence in between, and check that
    // every strong snare is still eight chugs from the previous one.
    Run a(Groove, false, 48000, 68);
    a.p.tempoMode = HalfTime;
    a.p.bpm = 136;
    a.p.pedal = Smart;
    a.p.sectionMode = 1;
    a.p.chorusStyle = Gallop;
    a.jam.set(a.p);
    a.play(4, .14, 16);
    const double bpm = a.jam.view.bpm;
    assert(a.jam.view.phase == Locked && std::abs(bpm - 68) < .2 && a.jam.view.learned);
    assert(a.jam.view.style == Groove);
    a.play(3, .34, 16);
    assert(a.jam.view.style == Gallop && a.jam.view.section == 2);
    a.play(1, 0, 16);
    assert(a.jam.view.style == Gallop && !a.jam.view.sectionQueued);
    a.play(3, .14, 16);
    assert(a.jam.view.style == Groove && a.jam.view.section == 1);
    assert(a.jam.view.phase == Locked && a.jam.view.bpm == bpm);
    int64_t previous = 0;
    int count = 0;
    for (auto hit : a.hits) {
        if (hit.drum != Snare || hit.velocity < 70) continue;
        if (previous) assert(std::abs(hit.frame - previous - 120 * a.rate / bpm) < 1.1);
        previous = hit.frame;
        ++count;
    }
    assert(count >= 21);
    puts("Half-time learned 68 BPM and kept its snare through two style changes and a silent bar.");
}

void sections() {
    for (int style : {Gallop, ReverseGallop}) {
        Run a(style);
        a.p.sectionMode = 1;
        a.p.chorusStyle = style == Gallop ? ReverseGallop : Gallop;
        a.p.pedal = Smart;
        a.jam.set(a.p);
        auto strum = [&](int part) { a.play(3, .14, 16, 29, 73, adKickPattern(part)); };
        strum(style);
        strum(a.p.chorusStyle);
        strum(style);
        assert(a.bars.size() == 9);
        for (int i = 0; i < 9; ++i)
            assert(a.bars[i].style == (i >= 4 && i < 7 ? a.p.chorusStyle : style));
        a.clock();
    }
    for (int length : {4, 8, 16}) {
        Run a(Rock);
        a.p.sectionMode = length;
        a.p.chorusStyle = Gallop;
        a.jam.set(a.p);
        a.play(1);
        a.until(length*4 - .5);
        assert(a.jam.view.sectionQueued && a.jam.view.style == Rock);
        a.until(length*4 + .5);
        assert(!a.jam.view.sectionQueued && a.jam.view.style == Gallop && a.jam.view.section == 2);
        a.p.drums = .4f;
        a.jam.set(a.p);
        a.until(length * 8 + 1);
        for (size_t i=0; i<a.bars.size(); ++i) {
            bool chorus = i / length % 2;
            assert(a.bars[i].style == (chorus ? Gallop : Rock));
            assert(a.bars[i].section == (chorus ? 2 : 1));
        }
        a.clock();
    }
    for (int sr : {44100,48000,96000}) {
        for (int change=0; change<3; ++change) {
            Run a(British, false, sr);
            a.p.sectionMode = 1;
            a.p.chorusStyle = Gallop;
            a.p.pedal = Smart;
            a.jam.set(a.p);
            a.play(3);
            assert(a.jam.view.learned && a.jam.view.section == 1 && !a.jam.view.sectionQueued);
            if (change == 0) a.play(3, .33);
            if (change == 1) a.play(3, .14, 16);
            if (change == 2) a.play(3, .14, 8, 3);
            assert(a.jam.view.section == 2 && a.jam.view.style == Gallop);
            a.play(1, 0);
            assert(a.jam.view.section == 2 && !a.jam.view.sectionQueued);
            a.play(2);
            assert(a.jam.view.section == 1 && a.jam.view.style == British);
            a.clock();
            assert(a.bars[3].section == 1 && a.bars[4].section == 2 && a.bars[8].section == 1);
        }
    }
    Run a(Groove);
    a.p.sectionMode = 1;
    a.p.pedal = Smart;
    a.jam.set(a.p);
    a.play(3);
    a.play(1, .48, 1, .3);
    a.play(1, 0);
    a.play(2, .25, 16, 1.2, 320);
    a.play(2);
    for (auto bar : a.bars) assert(bar.section == 1);
    a.play(3, .35);
    assert(a.jam.view.section == 2 && a.jam.view.style == Groove);
    a.p.sectionMode = 0;
    a.jam.set(a.p);
    a.until(49);
    assert(a.jam.view.section == 0);
    a.jam.rearm();
    assert(!a.jam.view.section && !a.jam.view.sectionQueued && !a.jam.view.learned);
    puts("Verse/chorus: 4/8/16 bars, input dynamics, density, sustain, high lead, rest, reset and return passed.");
}

void reactiveHands() {
    for (int sr : {44100, 48000, 96000}) {
        Run a(Groove, false, sr);
        a.p.pedal = Smart;
        a.jam.set(a.p);
        a.play(2, .16, 8, 38);
        assert(a.jam.view.feel == ADFeelMuted);
        auto rides = a.jam.view.hits[Ride] + a.jam.view.hits[Bell];
        a.play(2, .18, 4, 2.2, 170);
        assert(a.jam.view.feel == ADFeelOpen);
        assert(a.jam.view.hits[Ride] + a.jam.view.hits[Bell] > rides);
        a.play(1, 0);
        assert(a.jam.view.feel == ADFeelSpace);
        a.play(1, .14, 8, 35);
        assert(a.jam.view.feel == ADFeelMuted);
        assert(!a.jam.view.section && a.jam.view.style == Groove);
        for (int i = 1; i < 24; i += 2) assert(a.has(Snare, i, 70));
        a.clock();
        a.jam.rearm();
        assert(a.jam.view.feel == ADFeelRiff);
    }
    puts("Smart changed hands inside one groove and retained the snares through silence.");
}

void livePhrases() {
    // A clear lift at the start of a phrase can enter on beat three.
    // Retain the outgoing half-time snare even when the incoming style
    // has a different backbeat. Count bars from the guitar, not the click.
    Run a(Breakdown);
    a.p.sectionMode = 1;
    a.p.chorusStyle = Groove;
    a.jam.set(a.p);
    a.play(1);
    assert(a.jam.view.learned);
    a.play(3);
    a.play(4, .21, 8, 4);
    a.play(3);
    assert(a.bars[4].section == 1 && a.bars[5].section == 2);
    assert(a.has(Snare, 18, 70) && a.has(Snare, 19, 70));
    assert(a.has(Snare, 34, 70) && a.bars[9].section == 1);
    a.clock();

    // Sparse strumming above the bass range can teach a verse too.
    Run b(Rock);
    b.p.sectionMode = 1;
    b.jam.set(b.p);
    b.play(1, .11, 2, 6, 320);
    assert(b.jam.view.learned && b.jam.view.section == 1);
    b.play(2, 0);
    b.play(2, .18, 4, 2, 320);
    assert(b.jam.view.section == 1 && !b.jam.view.sectionQueued);
    puts("Early verse learning, half-bar handover and sparse high notes passed.");
}

void phrasing() {
    for (unsigned mask : {0x1051u, 0x5555u}) {
        Run a(Breakdown);
        a.p.pedal = Smart;
        a.jam.set(a.p);
        a.play(5, .14, 16, 29, 73, mask);
        bool answered = false;
        for (int bar = 1; bar < 5; ++bar) {
            answered |= a.has(China, bar * 4 + 1.5);
            assert(a.has(Snare, bar * 4 + 2, 70));
        }
        assert(answered == (mask == 0x1051));
    }
    Run b(HardRock);
    b.p.pedal = Smart;
    b.p.fills = 1;
    b.jam.set(b.p);
    b.play(1);
    b.until(10);
    assert(b.jam.view.feel == ADFeelSpace);
    for (auto h : b.hits)
        if (h.frame > 6 * b.beat) assert(h.drum < High || h.drum > Floor);
    b.jam.cueFill();
    b.until(13);
    assert(b.has(Floor, 11.75) && b.has(Crash, 12));

    // A turnaround contains two galloping beats. The rest of that bar
    // resolves to the riff and must not trigger a new part.
    Run c(Groove);
    c.p.sectionMode = 1;
    c.p.chorusStyle = Thrash;
    c.jam.set(c.p);
    c.play(4, .14, 16, 29, 73, 0x1515);
    c.play(1, .10, 16, 29, 73, 0x0177);
    assert(!c.jam.view.sectionQueued);
    c.play(1, .14, 16, 29, 73, 0x1515);
    assert(c.jam.view.section == 1 && c.jam.view.style == Groove);
    puts("Repeated accents, manual fills through rests and short turnarounds passed.");
}
}

int main() {
    scores();
    live();
    switching();
    boundaries();
    fills();
    sections();
    lockedSections();
    reactiveHands();
    livePhrases();
    phrasing();
}
