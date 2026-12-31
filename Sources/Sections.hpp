#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace ad {
// A section is a change in the drummer's part, never a clock reset.
// Measure the direct input before any monitor, amp, click or drum mix.
struct Sections {
    struct Beat {
        double absolute = 0, power = 0, low = 0, spectrum = 0;
        int count = 0, picks = 0, onsets = 0;

        double meanSquare() const { return power / std::max(1, count); }
        // A sustained chord fills the space between attacks. Short mutes
        // with the same peak have a lower mean-to-RMS ratio.
        double sustain() const { return absolute * absolute / (count * power + 1.e-18); }
    };
    struct Shape {
        double db = 0, sustain = 0, attacks = 0;
        // How often the guitar plays the second and fourth sixteenths.
        double early = 0, late = 0;
    };
    std::array<Beat, 3> beats{};
    Shape verse{};
    int mode = 0, bars = 0, learned = 0, collecting = -1;
    bool chorus = false, queued = false, pickup = false;

    bool nextChorus(int requested) const {
        return mode == requested && (chorus != queued);
    }

    // Set mode on the downbeat, so changing or disabling an arrangement
    // mid-bar can't skip a backbeat. Listen uses a four-bar example in Preview.
    bool downbeat(int requested, bool preview) {
        const int nextMode = requested == 1 && preview ? 4 : requested;
        const bool previous = chorus;
        if (mode != nextMode) {
            *this = {};
            mode = nextMode;
        } else if (queued) {
            chorus = !chorus;
            bars = 0;
        }
        queued = false;
        if (mode) ++bars;
        if (mode == 1) {
            beats = {};
            collecting = 0;
            if (pickup) attack(0);
            pickup = false;
        }
        return previous != chorus;
    }
    // Assign a slightly anticipated strum to the beat it was aiming for.
    // Two consecutive downstrokes can straddle the same clock interval.
    // This is analysis only, the kick is never delayed to match the grid.
    void attack(int slot) {
        if (collecting < 0) {
            if (slot == 0) pickup = true;
        } else if (slot < 12) {
            auto &b = beats[slot / 4];
            ++b.picks;
            b.onsets |= 1 << (slot % 4);
        }
    }
    void observe(float sample, double low, double total) {
        auto &b = beats[collecting];
        b.absolute += std::abs(sample);
        b.power += sample * sample;
        b.count++;
        b.low += low;
        b.spectrum += total;
    }
    static double median(double a, double b, double c) {
        return std::max(std::min(a, b), std::min(std::max(a, b), c));
    }
    // Decide at the start of beat four, leaving a beat for a turnaround.
    // Require activity across the bar. A stop, one accent, one held note
    // or a high solo must not trigger a section change by itself.
    void decide(float gate, bool lead) {
        if (mode != 1) {
            queued = mode >= 4 && bars >= mode;
            return;
        }
        collecting = -1;
        const auto &[a, b, c] = beats;
        int attacks = a.picks + b.picks + c.picks;
        double power = median(a.meanSquare(), b.meanSquare(), c.meanSquare());
        double low = (a.low + b.low + c.low) / (a.spectrum + b.spectrum + c.spectrum + 1.e-18);
        int active = int(a.picks > 0) + int(b.picks > 0) + int(c.picks > 0);
        if (attacks < 2 || active < 2 || power < gate * gate * .07)
            return;
        auto repeats = [&](int slot) {
            int count = 0;
            for (const auto &beat : beats)
                if (beat.onsets & (1 << slot)) ++count;
            return double(count);
        };
        Shape played{10 * std::log10(power + 1.e-18),
                     median(a.sustain(), b.sustain(), c.sustain()), double(attacks),
                     repeats(1), repeats(3)};
        // Scratched, tightly muted chords can have virtually no fundamental.
        // Accept these only with short strokes on all three beats. Ringing
        // high notes and a lead passage still need low-string support.
        const bool percussive = !lead && active == 3 && attacks >= 4 && played.sustain < .32;
        if (!percussive && low < (lead ? .18 : .055))
            return;
        if (!learned) {
            verse = played;
            learned = 1;
            return;
        }
        const double level = played.db - verse.db;
        const double space = played.sustain - verse.sustain;
        const double extra = played.attacks - verse.attacks;
        const bool stronger = level >= 4.2;
        const bool opened = space >= .18 && level >= -1.5;
        const bool busier = extra >= std::max(2.5, verse.attacks * .52) && level >= -.5;
        // Going from eighths to a gallop adds a repeated short stroke.
        // Reversing a gallop moves that stroke without adding any notes.
        // Require the new position on multiple beats, never a lone pickup.
        const bool early = played.early >= 2 && played.early - verse.early >= 1.5;
        const bool late = played.late >= 2 && played.late - verse.late >= 1.5;
        const bool reversed = (early && verse.late - played.late >= 1.5) ||
                              (late && verse.early - played.early >= 1.5);
        const bool gallop = !lead && level >= -2.5 && attacks >= 7 &&
                            (reversed || ((early || late) && extra >= .75));
        if (!chorus && (stronger || opened || busier || gallop)) {
            queued = bars >= 2;
        } else if (chorus) {
            // A different, lower threshold for the return avoids bouncing
            // at the boundary. A blank bar doesn't count as a return.
            queued = bars >= 2 && (level < -3. || (level < 2.4 && space < .11 && extra < 2. && !gallop));
        } else if (std::abs(level) < 4 && std::abs(space) < .18) {
            // Learn gradual gain changes, never the loud chorus itself.
            const double blend = learned == 1 ? .35 : .10;
            verse.db += (played.db - verse.db) * blend;
            verse.sustain += (played.sustain - verse.sustain) * blend;
            verse.attacks += (played.attacks - verse.attacks) * blend;
            verse.early += (played.early - verse.early) * blend;
            verse.late += (played.late - verse.late) * blend;
            learned = 2;
        }
    }
};
} // namespace ad
