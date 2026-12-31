#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace ad {
// The clock owns the beat numbers. Listen watches the dry guitar and
// chooses the part, without changing the clock or the player's kick mode.
struct Sections {
    struct Beat {
        double absolute = 0, power = 0, low = 0, spectrum = 0;
        int count = 0, picks = 0, onsets = 0;
        bool heldLow = false;
        double meanSquare() const { return power / std::max(1, count); }
        void add(float x, double bass, double total) {
            absolute += std::abs(x);
            power += x * x;
            low += bass;
            spectrum += total;
            ++count;
        }
    };
    struct Shape {
        double db = 0, sustain = 0, attacks = 0, bass = 0;
        // Fraction of beats with a stroke on each inner sixteenth.
        double early = 0, late = 0, typical = 0;
        bool anchored = false;
        void blend(const Shape &s, double amount) {
            db += amount * (s.db - db);
            sustain += amount * (s.sustain - sustain);
            attacks += amount * (s.attacks - attacks);
            bass += amount * (s.bass - bass);
            early += amount * (s.early - early);
            late += amount * (s.late - late);
            typical += amount * (s.typical - typical);
        }
    };
    struct Window {
        Shape shape{};
        int picks = 0, active = 0, sounding = 0, heldLow = 0;
        bool rhythm(bool lead, const Shape &verse) const {
            if (picks < 2 || active < 2 || sounding < 2) return false;
            // A solo played in quarters after a muted riff also gets
            // louder and more sustained. Give the lead detector three
            // beats to distinguish it from repeated low chord attacks.
            const bool sparse = verse.sustain < .32 && shape.sustain > .40 && shape.attacks <= 6;
            if (sparse && active < 3 && shape.bass >= .28) return false;
            // Muted scratches can have almost no fundamental. Ringing
            // chords can put the foot into Lead, but a low foundation
            // under several long strums can still cue the hands.
            if (lead) {
                if (sparse) {
                    if (active < 3 || shape.attacks > 5) return false;
                    // A string still ringing well past the pick is
                    // stronger evidence for a melody than an accent.
                    if (heldLow >= 2)
                        return shape.bass >= .5 && (shape.anchored || shape.bass > .6);
                    return (shape.anchored && shape.bass > .28) || shape.bass > .56;
                }
                bool broad = shape.sustain > .43 && shape.bass >= .1 && shape.bass < .22 &&
                             shape.attacks <= 10;
                // Let a sparse low line establish a regular chord rhythm
                // over at least three beats before it can move the kit.
                bool strums = shape.bass >= .18 &&
                              ((active >= 3 && shape.anchored && shape.attacks <= 5) || shape.sustain > .56);
                return broad || strums;
            }
            return shape.bass >= .045 || (shape.attacks >= 5 && shape.sustain < .32);
        }
    };
    std::array<Beat, 4> beats{};
    Beat opening{};
    Shape verse{}, high{};
    int mode = 0, bars = 0, learned = 0, collecting = -1, examples = 0;
    bool chorus = false, queued = false, pickup = false;
    bool candidate = false, changed = false;

    bool nextChorus(int requested) const {
        return mode == requested && (chorus != queued);
    }

    // Don't discard the player's first bars while Auto finds the pulse,
    // or wait for a low note to acknowledge a sparse, bright verse.
    void start() { mode = 1; }
    void seed(double period) {
        if (opening.count < 4 * period || opening.picks < 3 || examples) return;
        verse = describe(opening, opening.picks * 16. * period / opening.count);
        verse.typical = verse.db;
        if (opening.count >= 12 * period) examples = 1;
        learned = 1;
    }
    static Shape describe(const Beat &b, double attacks) {
        return {10 * std::log10(b.meanSquare() + 1.e-18),
                b.absolute * b.absolute / (b.count * b.power + 1.e-18), attacks,
                b.low / (b.spectrum + 1.e-18)};
    }
    void attack(int slot) {
        if (collecting < 0) {
            ++opening.picks;
            if (opening.picks >= 3) learned = 1;
        } else if (slot == 0 && collecting == 3) {
            // A strum just ahead of beat one belongs to the new bar.
            pickup = true;
        } else {
            auto &b = beats[slot / 4];
            ++b.picks;
            b.onsets |= 1 << (slot % 4);
        }
    }
    void observe(float sample, double low, double total, bool heldLow) {
        auto &b = collecting < 0 ? opening : beats[collecting];
        b.add(sample, low, total);
        b.heldLow |= heldLow;
    }
    Window measure(int length, float gate) const {
        Window w;
        Beat sum;
        std::array<double, 4> levels{};
        double early = 0, late = 0;
        bool anchored = true;
        for (int i = 0; i < length; ++i) {
            const auto &b = beats[i];
            levels[i] = b.meanSquare();
            w.picks += b.picks;
            w.active += b.picks > 0;
            w.heldLow += b.heldLow;
            w.sounding += b.meanSquare() > gate * gate * .07;
            // A missed middle eighth still leaves a downstroke and a
            // short stroke on one side of it. Give that a partial vote.
            anchored &= (b.onsets & 1) != 0;
            early += (b.onsets & 7) == 7 ? 1. : (b.onsets & 3) == 3 ? .6 : 0.;
            late += (b.onsets & 13) == 13 ? 1. : (b.onsets & 9) == 9 ? .6 : 0.;
            sum.absolute += b.absolute;
            sum.power += b.power;
            sum.count += b.count;
            sum.low += b.low;
            sum.spectrum += b.spectrum;
        }
        w.shape = describe(sum, 4. * w.picks / length);
        w.shape.anchored = anchored;
        // The middle beats by level are insensitive to a single accent.
        std::sort(levels.begin(), levels.begin() + length);
        w.shape.typical = 10 * std::log10(levels[(length - 1) / 2] + 1.e-18);
        w.shape.early = early / length;
        w.shape.late = late / length;
        return w;
    }

    struct Contrast {
        double level, space, extra;
        bool gallop, stronger, opening, busy;
        bool clear() const { return gallop || stronger || opening || busy; }
        bool lift() const {
            return level > 1.8 && (space > .06 || (extra <= -2.5 && space > -.02));
        }
    };
    Contrast compare(const Shape &s, bool lead) const {
        double level = s.db - verse.db, space = s.sustain - verse.sustain;
        double extra = s.attacks - verse.attacks;
        // When every beat is anchored, two consistent short strokes
        // can establish the direction of a fast gallop.
        double need = s.anchored && std::min(s.early, s.late) < .25 ? .5 : .65;
        bool early = s.early >= need && s.early - verse.early >= .4;
        bool late = s.late >= need && s.late - verse.late >= .4;
        bool reversed = (early && verse.late - s.late >= .4) ||
                        (late && verse.early - s.early >= .4);
        bool added = extra >= 1.75 && ((early && verse.early < .2 && s.late < .25) ||
                                      (late && verse.late < .2 && s.early < .25));
        bool gallop = !lead && level >= -2.5 && s.attacks >= 9 && s.attacks <= 14.5 &&
                      (reversed || added);
        // A louder return to short mutes isn't a second chorus.
        bool stronger = level >= (std::abs(space) > .04 ? 5. : 4.2) && space > -.07 &&
                        s.typical - verse.typical > 3.;
        bool opened = space >= .17 && level >= -1.5;
        // Fast doubles can lose a few quiet strokes. Look for attacks
        // on both inner sixteenths as well as stronger sustained sound.
        bool doubles = !lead && s.attacks >= 10 && s.early >= .25 && s.late >= .25 &&
                       level >= 1.4 && space > .06;
        bool busier = extra >= (doubles ? 3. : std::max(3., verse.attacks * .52)) &&
                      s.attacks <= 17 && level >= -.5;
        return {level, space, extra, gallop, stronger, opened, busier};
    }
    bool returned(const Shape &s, const Contrast &c) const {
        // A dense part can get quieter as the player digs in. Listen for
        // the space between strokes to return before changing the kit.
        if (high.attacks > verse.attacks + 2.5 && c.extra >= 2.5 && s.attacks > high.attacks - 2)
            return false;
        // A quieter chord in a ringing chorus can have the verse's
        // level and note count. Wait until the strings close up as well.
        if (high.sustain - verse.sustain > .075 && c.space > .048 &&
            s.sustain > high.sustain - .09)
            return false;
        bool riff = high.attacks + 2.5 < s.attacks && c.extra < 2.5 &&
                    c.level < 3.1 && c.space < .04;
        if (c.gallop && !riff) return false;
        bool back = c.level < 2.4 && c.space < .10 && c.extra < 2.6;
        bool tighter = high.sustain - s.sustain > .105 && c.space < .055;
        return c.level < -3. || back || tighter || riff;
    }

    void switchPart() {
        chorus = !chorus;
        bars = 0;
        candidate = queued = false;
    }

    // The drummer can respond on beat three when a new phrase opens
    // clearly, or a previous bar's tentative lift continues. A single
    // big accent and a held note can't supply two beats of evidence.
    bool halfway(int bar, float gate, bool lead) {
        auto w = measure(2, gate);
        if (w.picks >= 2 && w.sounding) learned = 1;
        if (!examples || bars < 2 || !w.rhythm(lead, verse)) return false;
        const auto &s = w.shape;
        auto c = compare(s, lead);
        bool phrase = bar % 4 == 0;
        if (!chorus) {
            bool broad = c.level > 1.7 && c.space > .10 && s.sustain > .43;
            if (!((phrase && broad) || (candidate && (c.lift() || c.stronger)))) return false;
            high = s;
        } else {
            if (!phrase || !returned(s, c)) return false;
        }
        switchPart();
        changed = true;
        bars = 1;
        return true;
    }

    // Beat four remains available for a fill on an unambiguous change.
    void decide(float gate, bool lead) {
        if (mode != 1) {
            queued = mode >= 4 && bars >= mode;
            return;
        }
        auto w = measure(3, gate);
        if (w.picks >= 2 && w.sounding) learned = 1;
        if (changed || !examples || bars < 2 || !w.rhythm(lead, verse)) return;
        auto c = compare(w.shape, lead);
        // Two syncopated beats can resemble a gallop if a pick falls just
        // over a grid line. Let beat four confirm before cueing a change.
        if (!chorus && c.gallop && std::max(w.shape.early, w.shape.late) < 1.)
            c.gallop = false;
        // Likewise, one missed short stroke needn't end a gallop.
        // Wait for the last beat if the same direction is still audible.
        if (chorus && ((high.early - verse.early >= .4 && w.shape.early > verse.early + .2) ||
                       (high.late - verse.late >= .4 && w.shape.late > verse.late + .2)))
            return;
        queued = chorus ? returned(w.shape, c) : c.clear() || (candidate && c.lift());
        if (queued && !chorus) high = w.shape;
    }

    // Learn from all four beats. Remember a less decisive lift across
    // the bar line so an ordinary turnaround needn't start a chorus.
    void finish(float gate, bool lead) {
        if (changed || collecting != 3) return;
        auto w = measure(4, gate);
        const auto &s = w.shape;
        if (!w.picks || !w.sounding) {
            candidate = false;
            return;
        }
        if (!examples) {
            learned = 1;
            if (w.active >= 2 || w.sounding >= 3) {
                verse = s;
                examples = 1;
            }
            return;
        }
        if (!w.rhythm(lead, verse)) {
            candidate = false;
            return;
        }
        auto c = compare(s, lead);
        if (chorus) {
            if (!queued && bars >= 2 && returned(s, c)) queued = true;
            if (!queued) high.blend(s, .2);
        } else {
            if (!queued && bars >= 2 && (c.clear() || (candidate && c.lift()))) {
                queued = true;
                high = s;
            }
            candidate = c.lift();
            if (!queued && !candidate && std::abs(c.level) < 3.5 && std::abs(c.space) < .14) {
                verse.blend(s, examples < 3 ? .32 : .09);
                examples = std::min(4, examples + 1);
            }
        }
    }

    bool downbeat(int requested, bool preview, float gate, bool lead) {
        int next = requested == 1 && preview ? 4 : requested;
        bool previous = chorus;
        if (mode != next) {
            *this = {};
            mode = next;
        } else {
            if (mode == 1) finish(gate, lead);
            if (queued) switchPart();
        }
        changed = queued = false;
        if (mode) ++bars;
        if (mode == 1) {
            beats = {};
            collecting = 0;
            if (pickup) attack(0);
            pickup = false;
        }
        return previous != chorus;
    }
};
} // namespace ad
