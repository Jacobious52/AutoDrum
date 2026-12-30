// Test the live tap with the same mixer used by the HAL callback.
#include "Clip.hpp"
#include <cassert>
#include <cstdio>
#include <memory>

using namespace ad;

int main() {
    auto tap = std::make_unique<ClipTap>();
    ADClipBlock b{};
    assert(!tap->begin());
    Jam jam;
    Kit kit;
    assert(kit.load("Resources/Forge.adk"));
    for (int monitor : {0, 1, 2, 3}) {
        jam.reset(48000, &kit, nullptr);
        auto p = defaults;
        p.monitor = monitor;
        p.tempoMode = FixedTempo;
        p.metronome = 1;
        p.bpm = 80;
        p.style = Groove;
        jam.set(p);
        tap->start(.5f, .25f);
        uint64_t first = 0;
        for (int length : {64, 128, 256, 512, 715, 8192}) {
            assert(tap->begin());
            std::vector<Stereo> expected;
            for (int j = 0; j < length; ++j) {
                float l, r, dl, dr;
                const float dry = j > 150 && j < 300 ? .16f : 0;
                if (j == 200)
                    jam.strike(Snare);
                jam.render(dry, l, r, dl, dr, .21f, -.4f);
                expected.push_back({.105f + .25f * dl, -.2f + .25f * dr});
                if (tap->append(.21f, -.4f, dl, dr))
                    tap->flush(1 + first + j, jam.view, p);
            }
            tap->flush(first + length, jam.view, p);
            tap->end();
            int n = 0;
            while (tap->read(b)) {
                assert(b.count && b.count <= AD_CLIP_FRAMES && b.first == first + n);
                assert(b.hostEnd == b.first + b.count && b.wetPeak == .4f);
                assert(b.style == Groove && b.pedal == Smart);
                for (unsigned i = 0; i < b.count; ++i, ++n) {
                    assert(b.samples[2*i] == expected[n].l);
                    assert(b.samples[2*i + 1] == expected[n].r);
                    if (first == 0)
                        assert(expected[n].l == .105f && expected[n].r == -.2f);
                }
            }
            assert(n == length && !tap->lost);
            first += n;
        }
        tap->stop();
        assert(!tap->begin());
    }
    // A stalled video writer never waits on the audio thread.
    tap->start(1, 1);
    assert(tap->begin());
    for (int i = 0; i < 2050; ++i) {
        tap->append(.1f, 0, 0, 0);
        tap->flush(i, jam.view, defaults);
    }
    tap->end();
    tap->stop();
    assert(tap->lost == 2 && tap->read(b) && b.first == 0);
    tap->start(1, 1);
    assert(!tap->read(b) && !tap->lost);
    tap->stop();
    puts("Movie tap: stereo wet + drums only, four monitor settings, clock, overflow and restart OK.");
}
