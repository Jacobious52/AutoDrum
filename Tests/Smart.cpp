// Exercise the complete live input and kick paths without a device or samples.
#include "Jam.hpp"
#include <cassert>
#include <cstdio>
#include <set>

using namespace ad;
namespace {
struct Session : Observer {
    Jam jam;
    ADParams p = defaults;
    int sr;
    std::vector<Hit> hits;
    std::vector<int64_t> picks, switches;
    explicit Session(int rate, int style = Metalcore) : sr(rate) {
        jam.reset(sr, nullptr, this);
        p.tempoMode = FixedTempo;
        p.style = style;
        p.bpm = 75;
        p.monitor = p.metronome = 0;
        p.fills = p.humanize = 0;
        jam.set(p);
    }
    void note(Hit event) override { hits.push_back(event); }
    // Use equally loud, equally spaced notes for both parts. A change in
    // rhythm, volume or transport is never the cue for a change of role.
    void play(double hz, double seconds, double decay = 1.8, double bend = 0, double level = .14,
              double offset = 0) {
        const int frames = std::lround(seconds * sr);
        for (int i = 0; i < frames; ++i) {
            const double t = i / double(sr);
            double phase = 2 * M_PI * hz * (t + bend * t * t) + offset;
            float x = 0;
            if (hz > 0) {
                double body = std::sin(phase) + .29 * std::sin(2*phase) + .17 * std::sin(4*phase);
                double edge = .35 * std::cos(2*M_PI*1733*t)*std::exp(-410*t);
                x = level * (body*std::exp(-t*decay) + edge) * std::min(1., (frames-i)/(.005*sr));
            }
            const auto count = jam.view.picks;
            const bool lead = jam.view.lead;
            const int64_t frame = jam.clock();
            float l, r, dl, dr;
            jam.render(x, l, r, dl, dr);
            if (jam.view.picks != count)
                picks.push_back(frame);
            if (jam.view.lead != lead)
                switches.push_back(frame);
        }
    }
    void chugs(int n, double dt = .20) {
        for (int i=0; i<n; ++i)
            play(i%3 ? 73 : 55, dt, 29);
    }
    void solo(int n, double dt = .20) {
        for (int i=0; i<n; ++i)
            play(213. + (i*61)%377, dt, 1.6, i%4 ? 0 : .08);
    }
    int count(int drum, int64_t from, int64_t to) const {
        return int(std::count_if(hits.begin(), hits.end(), [=](auto h) {
            return h.drum == drum && h.frame >= from && h.frame < to;
        }));
    }
};

void exchange(int sr, int mode) {
    Session x(sr);
    x.p.tempoMode = mode;
    x.p.bpm = mode == FixedTempo ? 75 : 150;
    x.jam.set(x.p);
    x.chugs(16);
    auto tempo = x.jam.view.bpm;
    // At full tempo these are eighths. A grid kick a fraction of a
    // millisecond ahead of the detector also counts, with no second hit.
    assert(tempo > 0 && !x.jam.view.lead && x.picks.size() == 16);
    for (auto pick : x.picks)
        assert(x.count(Kick, pick - sr/500, pick + 1) == 1);
    auto start = x.jam.clock();
    x.solo(20);
    assert(x.jam.view.lead && x.switches.size() == 1);
    assert(x.switches.front() - start < .46*sr);
    assert(x.picks.size() >= 34);
    const int during = x.count(Kick, start, x.jam.clock());
    assert(during >= 3 && during < 13);
    x.play(427, 1.3, .23, .02);  // bent sustain
    x.play(0, 1.03);           // leave the click grid on purpose
    assert(x.jam.view.lead && x.jam.view.bpm == tempo);
    const auto back = x.jam.clock();
    x.chugs(24, .1);
    assert(x.switches.size() == 2 && !x.jam.view.lead && x.switches.back() - back < .17*sr);
    assert(x.jam.view.bpm == tempo);
    for (int j = 0; j < 24; ++j) {
        const int64_t t = back + j * sr / 10;
        assert(x.count(Kick, t - sr/40, t + sr/40) == 1);
    }
    int64_t prevSnare = -1, prevKick = -1;
    for (auto hit : x.hits) {
        if (hit.drum == Kick) {
            assert(prevKick < 0 || hit.frame - prevKick >= .05*sr);
            prevKick = hit.frame;
        }
        if (hit.drum == Snare) {
            assert(prevSnare < 0 || std::abs(hit.frame - prevSnare - 120.*sr/tempo) < 1.1);
            prevSnare = hit.frame;
        }
    }
    printf("Smart %d Hz %.1f BPM: 16 chugs, %d kicks under 20 lead notes, 24 return kicks.\n",
           sr, tempo, during);
}

void phrases(int style) {
    Session x(48000, style);
    x.p.fills = 1;
    x.jam.set(x.p);
    x.chugs(16);
    x.solo(16 * 9);
    assert(x.switches.size() == 1 && x.jam.view.lead);
    const auto origin = x.picks.front();
    const int step = x.sr / 5;
    // Skip the handoff bar. Every accompaniment hit uses the existing
    // grid. Even a maximum fill must preserve the main style backbeats.
    std::set<int> patterns;
    for (int bar=2; bar<10; ++bar) {
        int mask = 0;
        for (int i=0; i<16; ++i) {
            auto time = origin + (bar*16 + i)*step;
            bool snare = style == Blast ? i%2 == 1 : style == Thrash ? i%4 == 2
                         : style == Breakdown ? i == 8 : i%8 == 4;
            assert(x.count(Snare, time - 1, time + 2) == int(snare));
            int kicks = x.count(Kick, time - 1, time + 2);
            assert(kicks <= 1 && (!snare || !kicks));
            if (kicks)
                mask |= 1 << i;
        }
        assert(mask & 1);
        patterns.insert(mask);
    }
    for (auto h : x.hits) {
        if (h.drum == Kick && h.frame >= origin + 32*step)
            assert(std::abs(std::remainder(double(h.frame - origin), double(step))) < 1.1);
    }
    assert(patterns.size() >= 3);
    assert(x.jam.view.hits[Floor] > 0);
    printf("Style %d: %zu distinct lead kick patterns with intact snares through fills.\n",
           style, patterns.size());
}

void controls() {
    Session x(48000);
    for (int i = 0; i < 24; ++i)
        x.play(i%4 == 2 ? 420 : 67, .16, i%4 == 2 ? 2 : 26);
    assert(x.switches.empty() && x.jam.view.hits[Kick] == 24);
    // Consecutive short muted notes on a high string still drive the pedal.
    for (int i = 0; i < 16; ++i)
        x.play(294, .12, 33);
    assert(x.switches.empty() && x.jam.view.hits[Kick] == 40);
    x.solo(12);
    assert(x.jam.view.lead);
    x.p.pedal = Follow;
    x.jam.set(x.p);
    assert(!x.jam.view.lead);
    auto kicks = x.jam.view.hits[Kick], picks = x.jam.view.picks;
    x.solo(18, .13);
    assert(x.jam.view.hits[Kick] - kicks == x.jam.view.picks - picks);
    x.p.pedal = Sixteenths;
    x.jam.set(x.p);
    kicks = x.jam.view.hits[Kick];
    x.solo(32, .1);
    assert(x.jam.view.hits[Kick] - kicks == 16 && !x.jam.view.lead);
    x.p.pedal = Smart;
    x.jam.set(x.p);
    x.solo(12);
    assert(x.jam.view.lead);
    x.play(63, .008);
    x.jam.rearm();
    kicks = x.jam.view.hits[Kick];
    x.play(0, .5);
    assert(!x.jam.view.lead && x.jam.view.phase == Waiting && x.jam.view.hits[Kick] == kicks);
    x.p.style = Chugs;
    x.jam.set(x.p);
    picks = x.jam.view.picks;
    x.solo(18, .13);
    assert(!x.jam.view.lead && x.jam.view.hits[Kick] - kicks == x.jam.view.picks - picks);
    puts("Accents, high mutes, pedal changes, rearm and Kicks only passed.");
}

void heldLead() {
    Session x(48000);
    x.p.tempoMode = HalfTime;
    x.p.bpm = 150;
    x.p.lockTempo = 0;
    x.jam.set(x.p);
    x.chugs(20);
    assert(x.jam.view.phase == Tracking && x.jam.view.bpm > 0);
    x.play(315, .83, .4);
    x.play(446, .89, .4);
    assert(x.jam.view.lead && x.switches.size() == 1);
    const auto bpm = x.jam.view.bpm;
    const auto start = x.jam.clock();
    x.play(330, 4.2, .16, .014);
    x.solo(19, .11);
    assert(x.jam.view.lead && x.jam.view.bpm == bpm);
    assert(x.count(Snare, start, x.jam.clock()) >= 3);
    x.play(0, 1.5);
    assert(x.jam.view.phase == Waiting && !x.jam.view.lead);
    puts("Unlocked tempo held under a long bend and reset on silence.");
}

void riffMemory() {
    // Move one offbeat in an otherwise identical riff. The supporting
    // foot should echo that particular accent, on alternating solo bars.
    for (int accent : {3, 5, 11}) {
        Session x(48000);
        for (int i = 0; i < 16 * 4; ++i) {
            if (i % 8 == 0 || i % 16 == accent)
                x.chugs(1);
            else
                x.play(0, .20);
        }
        assert(x.switches.empty());
        x.solo(16 * 5);
        assert(x.switches.size() == 1 && x.jam.view.lead);
        for (int bar : {6, 8}) {
            auto pos = x.picks.front() + (16 * bar + accent) * (x.sr / 5);
            assert(x.count(Kick, pos - 1, pos + 2) == 1);
        }
    }
    puts("Lead accompaniment remembered three different syncopated accents.");
}

void repeatedChanges() {
    Session x(48000, Groove);
    x.p.tempoMode = AutoTempo;
    x.p.bpm = 160;
    x.p.energy = x.p.fills = .66f;
    x.p.humanize = .31f;
    x.jam.set(x.p);
    x.chugs(16);
    const auto tempo = x.jam.view.bpm;
    assert(x.jam.view.phase == Locked && std::abs(tempo - 150) < .1);
    int returns = 0;
    for (int section = 0; section < 12; ++section) {
        const auto from = x.jam.clock();
        const int bar = x.jam.view.bar;
        // Keep the same clock through fast runs, bent notes, full rests
        // and off-grid re-entries. Do not reset the detector between them.
        x.solo(16, section % 2 ? .1 : .17);
        assert(x.jam.view.lead && x.count(Kick, from, x.jam.clock()) < 13);
        x.play(380, .42, .36, .1);
        x.play(0, section % 3 ? .135 : 2.08);
        assert(x.jam.view.lead && x.jam.view.bar > bar);
        auto back = x.jam.clock();
        x.chugs(16, .10);
        assert(!x.jam.view.lead && x.jam.view.bpm == tempo);
        assert(x.jam.view.phase == Locked && x.switches.size() == size_t(2 * (section + 1)));
        for (int i = 0; i < 16; ++i) {
            const int64_t t = back + i * x.sr / 10;
            returns += x.count(Kick, t - x.sr/40, t + x.sr/40) == 1;
        }
    }
    assert(returns >= 12 * 15);
    int64_t previous = -1;
    for (auto h : x.hits) {
        if (h.drum != Snare || h.velocity < 70)
            continue;  // ignore the quieter ghost notes
        if (previous >= 0)
            assert(std::abs(h.frame - previous - 120.*x.sr/tempo) <= 2 + .006*.31*x.sr);
        previous = h.frame;
    }
    assert(previous > x.jam.clock() - x.sr);
    printf("One continuous Groove jam: 12 solos, %d/192 chugs within 25 ms, stable snares.\n",
           returns);
}

void laidBackEighths() {
    Session x(48000, Groove);
    x.p.bpm = 150;
    x.jam.set(x.p);
    x.chugs(16);
    assert(x.jam.view.hits[Kick] > 16);  // doubles between the strokes
    x.play(0, .04);                       // play behind the locked beat
    const auto start = x.jam.clock();
    x.chugs(48);
    for (int i = 0; i < 48; ++i) {
        const auto t = start + i * x.sr / 5;
        assert(x.count(Kick, t, t + x.sr / 500) == 1);
    }
    const auto rest = x.jam.clock();
    x.play(0, 6.4);
    assert(x.count(Kick, rest, x.jam.clock()) >= 7);
    puts("Smart followed all 48 late eighths and kept backing kicks through the rest.");
}

void lowStrings(int sr) {
    for (int pitch : {51, 65, 82, 110}) {
        Session x(sr, Groove);
        auto line = [&](float decay, bool moving) {
            for (int j = 0; j < 16; ++j)
                x.play(pitch * (moving ? 1. + .07 * (j % 4) : 1.), .17, decay);
        };
        line(26, true);
        line(28, false);
        assert(x.switches.empty());
        auto start = x.jam.clock();
        line(1.2f, true);
        line(1.7f, false);
        assert(x.jam.view.lead && x.switches.size() == 1);
        assert(x.count(Kick, start, x.jam.clock()) < 15);
        auto back = x.jam.clock();
        line(26, false);
        assert(!x.jam.view.lead && x.switches.size() == 2);
        assert(x.switches[1] - back < .28 * sr);
        assert(x.count(Kick, back, x.jam.clock()) >= 15);
        assert(x.jam.view.bpm == 75);
        x.solo(10);
        assert(x.jam.view.lead);
        // A descent from a high solo onto a low string must stay in
        // accompaniment even across several equally low notes.
        start = x.jam.clock();
        line(1.6f, false);
        assert(x.jam.view.lead && x.switches.size() == 3);
        assert(x.count(Kick, start, x.jam.clock()) <= 7);
    }
    printf("Low strings at %d Hz: muted, moving, repeated and descending lines passed.\n", sr);
}

void lowReturn(int sr) {
    // This stroke falls between beats. Only a response to the attack can
    // put the first kick there. No pitch change distinguishes the handoff.
    for (int pitch : {55, 82, 98}) {
        Session x(sr);
        x.chugs(16);
        for (int i = 0; i < 16; ++i)
            x.play(pitch, .20, 1.3);
        assert(x.jam.view.lead);
        x.play(0, .135);
        const auto first = x.jam.clock();
        x.play(pitch, .20, 29);
        assert(x.count(Kick, first, first + sr / 40) == 1);
        assert(!x.jam.view.lead);
        // A gap alone is insufficient to resume following every note.
        for (int i = 0; i < 16; ++i)
            x.play(pitch, .20, 1.3);
        assert(x.jam.view.lead);
        const auto line = x.jam.clock();
        for (int i = 0; i < 16; ++i) {
            x.play(0, .072);
            x.play(pitch, .128, 1.3);
            assert(x.jam.view.lead);
        }
        assert(x.count(Kick, line, x.jam.clock()) < 12);
        assert(x.jam.view.bpm == 75);
    }
    printf("Offbeat low returns and separated lead notes passed at %d Hz.\n", sr);
}

void lowPhase() {
    // Different pick phases move the peak between the early analysis
    // windows. Exercise a low E, F, A and Bb near the longest periods.
    for (double hz : {41.20, 43.65, 55., 58.27}) {
        for (int j = 0; j < 8; ++j) {
            Session x(48000);
            x.chugs(8);
            for (int i = 0; i < 8; ++i)
                x.play(hz, .2, 18., 0, .14, j * M_PI / 4);
            assert(x.switches.empty());
            for (int i = 0; i < 8; ++i)
                x.play(hz, .2, 2.8, 0, .14, j * M_PI / 4);
            assert(x.jam.view.lead && x.switches.size() == 1);
        }
    }
    puts("Repeated low E through Bb retained articulation across eight starting phases.");
}
}

int main() {
    for (int rate : {44100, 48000, 96000})
        for (int mode : {FixedTempo, HalfTime, AutoTempo})
            exchange(rate, mode);
    for (int style = Metalcore; style < Chugs; ++style)
        phrases(style);
    controls();
    heldLead();
    riffMemory();
    repeatedChanges();
    laidBackEighths();
    lowPhase();
    for (int sr : {44100, 48000, 96000}) {
        lowStrings(sr);
        lowReturn(sr);
    }
}
