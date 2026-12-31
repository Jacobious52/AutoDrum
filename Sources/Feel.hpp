#pragma once
#include "Bridge.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace ad {
// Follow the articulation between guitar attacks, independently of tempo
// and section changes. A player can open the hats for a single chord.
struct Feel {
    struct Slice {
        double power = 0, absolute = 0, low = 0, total = 0;
        int samples = 0, picks = 0;
        void add(const Slice &s) {
            power += s.power;
            absolute += s.absolute;
            low += s.low;
            total += s.total;
            samples += s.samples;
            picks += s.picks;
        }
    };
    // Eight 50 ms slices. No note buffer or latency on the guitar path.
    std::array<Slice, 8> recent{};
    Slice current{};
    int head = 0, count = 0, quiet = 0, age = 0;
    int open = 0, tight = 0, release = 0;
    double level = 0;
    int state = ADFeelRiff;

    void update(float x, double low, double total, bool attack, double sr, float gate) {
        current.power += x * x;
        current.absolute += std::abs(x);
        current.low += low;
        current.total += total;
        current.picks += attack;
        if (++current.samples * 20 < sr) return;
        double floor = gate * gate * .06;
        quiet = current.power < floor * current.samples ? std::min(10, quiet + 1) : 0;
        recent[head] = current;
        current = {};
        head = (head + 1) % recent.size();
        count = std::min(int(recent.size()), count + 1);
        if (count < 5) return;
        Slice bar;
        for (auto &s : recent) bar.add(s);
        double mean = bar.power / bar.samples;
        double sustain = bar.absolute * bar.absolute / (bar.power * bar.samples + 1.e-18);
        double bass = bar.low / (bar.total + 1.e-18);
        int holes = 0;
        for (auto &s : recent)
            holes += s.power < mean * .14 * s.samples;
        bool sounding = quiet < 2 && mean > floor;
        if (sounding)
            level += (mean - level) * (level > 0 ? .02 : 1.);
        // Require sustained energy, not just one loud downstroke. A
        // change from short mutes into broad chords is quicker to hear.
        bool push = mean > level * 2.25 || (mean > level * 1.6 && bar.picks >= 2);
        bool ringing = sounding && !holes && sustain > (push ? .48 : .50) &&
                       (bass < .37 || sustain > .57) && bar.picks <= 3 && mean > .62 * level;
        bool muted = sounding && bar.picks > 0 &&
                     (sustain < .32 || (holes >= 2 && sustain < .37));
        open = ringing ? std::min(12, open + 1) : std::max(0, open - 2);
        tight = muted ? std::min(8, tight + 1) : std::max(0, tight - 1);
        bool closing = state == ADFeelOpen &&
                       (holes || sustain < .43 || (bass > .45 && sustain < .53) || bar.picks > 3);
        bool relaxing = state == ADFeelMuted && !muted && sustain > .4;
        release = closing || relaxing ? std::min(12, release + 1) : std::max(0, release - 2);
        int target = state;
        if (quiet >= 10)
            target = ADFeelSpace;
        else if (state == ADFeelSpace && sounding && bar.picks)
            target = ADFeelRiff;
        else if (age >= 12 || state == ADFeelRiff) {
            if (open >= (push ? 3 : 9)) target = ADFeelOpen;
            else if (tight >= 6) target = ADFeelMuted;
            else if (release >= 9) target = ADFeelRiff;
        }
        if (target != state) release = 0;
        age = state == target ? std::min(age + 1, 100) : 0;
        state = target;
    }
};
} // namespace ad
