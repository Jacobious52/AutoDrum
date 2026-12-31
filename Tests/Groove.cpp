// End-to-end tests for the hands-free jam controls. Drive the detector with
// sample-accurate pick attacks and inspect actual event times and audio.
#include "Jam.hpp"
#include <cassert>
#include <cstdio>
#include <random>

using namespace ad;
namespace {
struct Run final : Observer {
    Jam jam;
    ADParams p = defaults;
    double sr, onset = -100, level = .16;
    bool ring = false;
    std::vector<Hit> events;
    std::vector<double> picks, clicks;
    float monitorPeak = 0, stemPeak = 0;
    explicit Run(int sampleRate = 48000) : sr(sampleRate) {
        jam.reset(sr, nullptr, this);
        p.monitor = 0;
        p.humanize = p.fills = 0;
        p.style = Groove;
    }
    void note(Hit h) override { events.push_back(h); }
    std::vector<Hit> hits(int drum) const {
        std::vector<Hit> result;
        for (auto h : events)
            if (h.drum == drum)
                result.push_back(h);
        return result;
    }
    std::vector<Hit> backbeats() const {
        auto snares = hits(Snare);
        std::erase_if(snares, [](Hit h) { return h.velocity < 70; }); // Exclude Groove ghost notes.
        return snares;
    }
    double time() const { return jam.clock() / sr; }
    void until(double end) {
        const int64_t stop = std::llround(end * sr);
        for (; jam.clock() < stop;) {
            double t = time(), dt = t - onset;
            float x = 0;
            if (dt < (ring ? 3.5 : .13))
                x = level * (std::sin(2 * M_PI * 71 * dt) * std::exp(-(ring ? .4 : 32) * dt) +
                           .28 * std::cos(2 * M_PI * 1487 * dt) * std::exp(-280 * dt));
            float l, r, dl, dr;
            auto previous = jam.view.picks;
            jam.render(x, l, r, dl, dr);
            if (previous != jam.view.picks)
                picks.push_back(t);
            // With no sample bank or guitar monitoring, only the metronome
            // can be audible. It must never get written to either stem.
            assert(l == r && std::isfinite(l) && std::abs(l) <= .94f);
            if (std::abs(l) > .0001 && (clicks.empty() || t - clicks.back() > .1))
                clicks.push_back(t);
            monitorPeak = std::max(monitorPeak, std::abs(l));
            stemPeak = std::max({stemPeak, std::abs(dl), std::abs(dr)});
        }
    }
    void pickAt(double t, bool sustain = false) {
        until(t);
        onset = time();
        ring = sustain;
    }
};

void locked(int rate, int tempo, int mode) {
    Run run(rate);
    auto &j = run.jam;
    run.p.tempoMode = mode;
    run.p.bpm = mode == HalfTime ? tempo * 2 : tempo;
    j.set(run.p);
    double tick = 15. / tempo;
    double interval = mode == HalfTime ? tick : 2 * tick;
    for (int n = 0; n < 8; ++n)
        run.pickAt(.1 + interval * n, n == 7);
    run.until(.1 + 8 * interval);
    const double locked = j.view.bpm;
    assert(j.view.phase == Locked && std::abs(locked - tempo) < .2);
    // Let the last string ring, then go completely silent for several bars.
    run.until(.1 + 64 * tick);
    assert(run.picks.size() == 8 && j.view.phase == Locked && j.view.bpm == locked);
    assert(j.view.bar >= 4 && j.view.hits[Snare] >= 7);
    assert(j.view.hits[Kick] > 12);
    // Change subdivision, move off the grid, then leave more space.
    for (double step : {64., 65.3, 66.6, 68., 72., 73., 74., 75., 76., 79.4, 85., 87.5})
        run.pickAt(.1 + step * tick);
    run.until(.1 + 95 * tick);
    assert(run.picks.size() == 20);
    assert(j.view.phase == Locked && j.view.bpm == locked);
    auto backbeats = run.backbeats();
    assert(backbeats.size() >= 11);
    for (size_t i = 1; i < backbeats.size(); ++i) {
        double gap = (backbeats[i].frame - backbeats[i - 1].frame) / run.sr;
        assert(std::abs(gap - 120. / locked) < 1.1 / rate);
    }
    // Changing intensity, switching to Fixed, and turning on the click
    // mid-song must not interrupt a running groove.
    auto phase = j.view.progress;
    run.p.energy = .9;
    run.p.tempoMode = FixedTempo;
    run.p.bpm = locked;
    j.set(run.p);
    assert(j.view.phase == Fixed && j.view.progress == phase);
    run.until(run.time() + 2.5);
    assert(run.clicks.empty() && j.view.phase == Fixed);
    run.p.tempoMode = mode;
    run.p.bpm = 160;
    j.set(run.p);
    assert(j.view.phase == Waiting);
    double start = run.time() + .05;
    for (int i = 0; i < 8; ++i)
        run.pickAt(start + i * .1875);
    run.until(start + 2.);
    assert(j.view.phase == Locked && std::abs(j.view.bpm - (mode == HalfTime ? 80 : 160)) < .25);
    j.rearm();
    auto count = run.events.size();
    run.until(run.time() + 2.);
    assert(j.view.phase == Waiting && j.view.bpm == 0 && run.events.size() == count);
    printf("Lock %d Hz, %.2f BPM held for six bars with %zu backbeats and no tempo resets\n",
           rate, locked, backbeats.size());
}

void openings() {
    // Vary the first notes before the lock, including skipped chugs and
    // a stray pickup. Measure the first decision, not a later correction.
    int good = 0, total = 0, largeErrors = 0;
    for (int mask : {0x5555, 0xffff, 0x1111, 0x5d97, 0x5105, 0x5545, 0xdddd, 0x5554}) {
        for (int i = 0; i < 1500; ++i) {
            // Every opening must be reproducible even if the previous
            // one took a different number of picks to lock.
            std::mt19937 rng(12319 + total);
            std::normal_distribution<double> jitter(0., .009);
            double bpm = 110 + rng() % 76;
            Tracker tracker;
            Tracker::Pulse pulse;
            if (mask == 0x5554)
                tracker.remember(-.081);
            for (int step = 0; step < 48 && !pulse.tempo; ++step) {
                if (!(mask & (1 << (step % 16))))
                    continue;
                double time = step * 15. / bpm + jitter(rng);
                if (tracker.count && time - tracker.at[tracker.count - 1] < .057)
                    continue;
                tracker.remember(time);
                pulse = tracker.acquire(136);
                if (tracker.count < 4)
                    assert(!pulse.tempo);
            }
            double error = std::abs(pulse.tempo / bpm - 1);
            good += error < .03;
            largeErrors += error > .07;
            ++total;
        }
    }
    printf("Uneven openings: %d/%d locked within 3%%, %d over 7%%\n", good, total, largeErrors);
    assert(good >= total * .90 && largeErrors < total * .03);
}

// A level change can move the first pick by a few milliseconds. Keep
// the intended pulse even if a late second pick crosses a grid boundary.
void ambiguousOpening() {
    constexpr int positions[] = {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    for (double bpm : {87., 95., 100., 105.}) {
        for (double hint : {bpm, 160.}) {
            for (int ms = -14; ms <= 2; ms += 2) {
                const int offsets[] = {ms, 28, 1, -6, -4, -7, -4, -2, -5, 1, 2, 0};
                Tracker tracker;
                Tracker::Pulse pulse;
                for (size_t i = 0; i < std::size(positions) && !pulse.tempo; ++i) {
                    tracker.remember(.1 + positions[i] * 30. / bpm + offsets[i] * .001);
                    pulse = tracker.acquire(hint);
                }
                double expected = hint == bpm ? bpm : 2 * bpm;
                assert(std::abs(pulse.tempo / expected - 1) < .015);
                assert(std::abs(pulse.origin - .1) < .035);
            }
        }
    }
    puts("Opening pulse and phase stable at 72 combinations of pick timing and reference.");
}

void softFirstPick() {
    for (double bpm : {120., 136., 154., 160.}) {
        const double gap = 30 / bpm;
        for (double miss : {-.018, .016, .020, .025}) {
            Tracker tracker;
            Tracker::Pulse pulse;
            for (int i = 0; i < 7 && !pulse.tempo; ++i) {
                tracker.remember(.12 + i * gap + (i == 0 ? miss : .0006 * (i % 2)));
                pulse = tracker.acquire(160);
            }
            assert(std::abs(pulse.tempo - bpm) < .5);
            assert(std::abs(pulse.origin - .12) < .003);
        }
    }
    puts("A late or early first pick kept beat one aligned to the steady chugs.");
}

// Exercise the signal path as well as the onset-only estimator. All cases
// start with the same neutral reference, without a metronome or MIDI.
void liveOpenings(int rate) {
    for (double bpm : {86., 92., 123., 174., 188.}) {
        Run a(rate);
        a.jam.set(a.p);
        for (int i = 0; i < 8; ++i)
            a.pickAt(.1 + 30 * i / bpm);
        a.until(.1 + 30 * 8 / bpm);
        assert(a.jam.view.phase == Locked && std::abs(a.jam.view.bpm - bpm) < .5);
    }
    constexpr int noiseMs[] = {0, 13, -13, 21, -9, -18, 19, 10, -19, -7, 25, -8, 19, 24, 10, -12};
    struct Case { int tempo; unsigned mask; };
    for (auto [bpm, mask] : {Case{88, 0x5551}, Case{94, 0x5d55}, Case{134, 0x534b}, Case{184, 0x5d97}}) {
        Run a(rate);
        a.p.sectionMode = 1;
        a.jam.set(a.p);
        for (int i = 0; i < 48; ++i) {
            if (!(mask & (1 << (i % 16)))) continue;
            double time = .12 + 15. * i / bpm + .001 * noiseMs[(i + 5 * (i / 16)) % 16];
            a.pickAt(time);
            a.level = i % 4 == 0 ? .16 : .11;
        }
        a.until(.12 + 720. / bpm);
        assert(a.jam.view.phase == Locked && a.jam.view.learned);
        assert(std::abs(a.jam.view.bpm - bpm) <= 2);
    }
    // Allow an entire beat of silence between the opening strokes.
    Run sparse(rate);
    sparse.p.bpm = 90;
    sparse.jam.set(sparse.p);
    for (int i = 0; i < 5; ++i) sparse.pickAt(.1 + i * (120. / 90));
    sparse.until(6);
    assert(sparse.jam.view.phase == Locked && std::abs(sparse.jam.view.bpm - 90) < .1);
    printf("Live openings at %d Hz passed, including gaps, offbeats and fast runs.\n", rate);
}

void scaleTempo() {
    Run a;
    a.p.sectionMode = 1;
    a.jam.set(a.p);
    for (int i = 0; i < 20; ++i) a.pickAt(.1 + .25 * i);
    a.until(5.23);
    auto &v = a.jam.view;
    assert(v.phase == Locked && std::abs(v.bpm - 120) < .1 && v.learned);
    a.p.tempoMode = FixedTempo;
    for (int bpm : {60, 120}) {
        const int bar = v.bar;
        const double phase = v.progress;
        a.p.bpm = bpm;
        a.jam.set(a.p);
        assert(v.bpm == bpm && v.phase == Fixed && v.bar == bar && v.progress == phase);
        const double time = a.time();
        a.until(time + 240. / bpm);
        assert(v.bar == bar + 1 && v.learned && a.clicks.empty());
        assert(std::abs(v.progress - phase) < .0001);
        int count = 0;
        for (auto h : a.backbeats())
            if (h.frame >= time * a.sr) ++count;
        assert(count == 2);
    }
    puts("Halving and doubling kept the verse and beat, with no click or extra snare.");
}

void fixed(int rate, float tempo, double offset) {
    Run run(rate);
    auto &j = run.jam;
    run.p.tempoMode = FixedTempo;
    run.p.pedal = Follow;
    run.p.bpm = tempo;
    run.p.drums = 3.7f;
    j.set(run.p);
    const double beat = 60. / tempo;
    run.until(.5 * beat);
    float accent = run.monitorPeak;
    run.monitorPeak = 0;
    run.until(3.5 * beat);
    assert(run.monitorPeak > .1 && accent > run.monitorPeak * 1.2);
    run.until(7.8 * beat);
    assert(j.view.phase == CountingIn && j.view.beat == 3 && j.view.bar == 2);
    assert(run.events.empty() && run.picks.empty() && run.clicks.size() == 8);
    assert(run.stemPeak == 0);
    for (int i = 0; i < 8; ++i)
        assert(std::abs(run.clicks[i] - i * beat) < 3. / rate);
    run.pickAt(8 * beat + offset);
    run.until(run.onset + .01);
    assert(j.view.phase == Fixed && j.view.bpm == tempo);
    assert(j.view.bar == 1);
    assert(run.picks.size() == 1 && run.hits(Kick).size() == 1);
    assert(std::abs(run.hits(Kick)[0].frame / run.sr - run.onset) < .002);
    run.monitorPeak = 0;
    run.until(16 * beat);
    // No more clicks, even after multiple silent bars. The kit has kept
    // the exact phase of the original metronome, including a late entry.
    assert(run.monitorPeak == 0 && run.stemPeak == 0 && j.view.phase == Fixed);
    if (offset <= .018)
        assert(run.hits(Crash).size() == 1);
    auto list = run.backbeats();
    assert(list.size() == 4);
    for (size_t i = 0; i < list.size(); ++i)
        assert(std::abs(list[i].frame / run.sr - (9 + 2 * i) * beat) < 1.1 / rate);
    assert(run.hits(Kick).size() == 1);
    j.rearm();
    auto n = run.events.size();
    run.until(run.time() + 1.5 * beat);
    assert(run.monitorPeak > .1 && j.view.phase == CountingIn && run.events.size() == n);
    run.p.metronome = 0;
    j.set(run.p);
    run.until(run.time() + .3);
    assert(j.view.phase == Waiting);
    run.pickAt(run.time());
    run.until(run.time() + 2.5 * beat);
    assert(j.view.phase == Fixed && run.hits(Kick).size() == 2);
    auto last = run.backbeats().back();
    assert(std::abs(last.frame / run.sr - run.picks.back() - beat) < 1.1 / rate);
}

void entryBeats() {
    for (int beat : {0, 1, 2, 3}) {
        for (int bars : {1, 2, 5}) {
            Run run;
            run.p.tempoMode = FixedTempo;
            run.p.bpm = 120;
            run.p.fills = 1;
            run.jam.set(run.p);
            double origin = bars * 2.;
            // Pick just ahead of the desired beat. The kit should take
            // its first bar from the click without spending a fill early.
            run.pickAt(origin + .5 * beat - .015);
            run.until(origin + 1.95);
            auto snares = run.backbeats();
            assert(snares.size() == (beat < 2 ? 2 : 1));
            assert(std::abs(snares.back().frame / run.sr - origin - 1.5) < .0001);
            assert(run.hits(Floor).empty() && run.jam.view.bar == 1);
            assert(int(run.clicks.size()) == bars * 4 + beat);
        }
    }
    puts("Entry on any of four beats after 1, 2 or 5 count-in bars passed.");
}

void kicks(int pedal) {
    Run run;
    run.p.bpm = 75;
    run.p.pedal = pedal;
    run.p.tempoMode = FixedTempo;
    run.p.metronome = 0;
    run.jam.set(run.p);
    constexpr double tick = .2;
    for (int i = 0; i < 16; ++i)
        run.pickAt(i * tick);
    for (int i = 32; i < 64; ++i)
        run.pickAt(i * tick / 2);
    run.until(31.9 * tick);
    auto fast = run.hits(Kick);
    assert(run.picks.size() == 48);
    if (pedal != Sixteenths) {
        assert(fast.size() == run.picks.size());
        for (size_t i = 0; i < fast.size(); ++i)
            assert(fast[i].frame == std::llround(run.picks[i] * run.sr));
    }
    if (pedal == Smart)
        assert(fast[8].velocity > fast[9].velocity + 10);
    for (int i = 32; i < 64; i += 4)
        run.pickAt(i * tick);
    run.until(63.9 * tick);
    auto sparse = run.hits(Kick);
    run.until(95.9 * tick);
    auto all = run.hits(Kick);
    if (pedal == Smart) {
        assert(sparse.size() > fast.size() + 8 && sparse.size() <= fast.size() + 12);
        assert(all.size() >= sparse.size() + 4 && all.size() <= sparse.size() + 6);
        for (size_t i = fast.size(); i < all.size(); ++i) {
            double pos = (all[i].frame / run.sr - run.picks.front()) / tick;
            assert(std::abs(pos - std::round(pos)) < .001);
        }
        // A pick just after a supporting kick must not produce a flam.
        run.pickAt(96 * tick + .02);
        run.until(96 * tick + .1);
        assert(run.hits(Kick).size() == all.size() + 1);
    } else if (pedal == Follow) {
        assert(run.picks.size() == all.size());
    } else {
        assert(fast.size() == 32 && sparse.size() == 64 && all.size() == 96);
    }
    printf("%s kicks for fast, sparse and resting bars: %zu, %zu, %zu\n",
           pedal == Follow ? "Follow" : pedal == Smart ? "Smart" : "16ths",
           fast.size(), sparse.size() - fast.size(), all.size() - sparse.size());
}

void switches() {
    Run run;
    auto &j = run.jam;
    run.p.bpm = 120;
    run.p.tempoMode = FixedTempo;
    j.set(run.p);
    run.until(.75);
    assert(run.clicks.size() == 2);
    run.p.bpm = 60;
    j.set(run.p);
    run.until(1.9);
    assert(run.clicks.size() == 3 && std::abs(run.clicks.back() - 1.25) < .001);
    assert(j.view.phase == CountingIn && j.view.bpm == 60);
    run.p.style = Chugs;
    j.set(run.p);
    run.pickAt(2.);
    run.until(4.);
    assert(run.clicks.size() == 3 && run.events.size() == 1 && run.hits(Kick).size() == 1);
    run.p.style = Groove;
    run.p.tempoMode = AutoTempo;
    run.p.bpm = 120;
    j.set(run.p);
    for (int n = 0; n < 9; ++n)
        run.pickAt(4.5 + n * .25);
    run.until(6.55);
    assert(j.view.phase == Locked);
    run.p.lockTempo = 0;
    j.set(run.p);
    assert(j.view.phase == Tracking);
    auto pos = j.view.progress;
    run.p.lockTempo = 1;
    j.set(run.p);
    assert(j.view.phase == Locked && j.view.progress == pos);
    run.until(8.);
    assert(j.view.phase == Locked);
    run.p.lockTempo = 0;
    j.set(run.p);
    run.until(8.01);
    assert(j.view.phase == Waiting);
}
}

int main() {
    openings();
    ambiguousOpening();
    softFirstPick();
    for (int rate : {44100, 48000, 96000}) liveOpenings(rate);
    scaleTempo();
    locked(44100, 60, HalfTime);
    locked(48000, 68, HalfTime);
    locked(96000, 137, AutoTempo);
    for (double offset : {-.015, .0, .018, .105}) {
        fixed(44100, 68, offset);
        fixed(48000, 123, offset);
        fixed(96000, 190, offset);
    }
    puts("Metronome handoff and stem isolation passed at 12 entry times.");
    entryBeats();
    for (int pedal : {Follow, Smart, Sixteenths})
        kicks(pedal);
    switches();
}
