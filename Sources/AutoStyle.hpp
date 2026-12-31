#pragma once
#include "Bridge.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>

namespace ad {
enum Style {
    Metalcore = ADStyleMetalcore, Breakdown = ADStyleBreakdown, Thrash = ADStyleThrash,
    Blast = ADStyleBlast, Groove = ADStyleGroove, Chugs = ADStyleChugs,
    British = ADStyleBritish, Gallop = ADStyleGallop, ReverseGallop = ADStyleReverse,
    Rock = ADStyleRock, HardRock = ADStyleHardRock, Punk = ADStylePunk,
    NewWave = ADStyleNewWave, Funk = ADStyleFunk, Shuffle = ADStyleShuffle, Reggae = ADStyleReggae,
    StyleCount = ADStyleCount
};

// A dry-input observer. A pick still goes straight to the foot. Only the
// accompaniment waits for a phrase boundary. All times are in units of
// the running drum clock, including when the player changes the BPM.
class AutoStyle {
    struct Sound {
        double absolute = 0, power = 0, low = 0, spectrum = 0;
        int frames = 0, solo = 0;
        void add(float x, float bass, float total, bool lead) {
            absolute += std::abs(x);
            power += x * x;
            low += bass;
            spectrum += total;
            ++frames;
            solo += lead;
        }
        void merge(const Sound &other) {
            absolute += other.absolute;
            power += other.power;
            low += other.low;
            spectrum += other.spectrum;
            frames += other.frames;
            solo += other.solo;
        }
    };
    struct Beat {
        Sound sound;
        int index = -1;
        unsigned mask = 0;
        int picks = 0, tails = 0, pitched = 0;
        double error = 0;
        unsigned thirds = 0;
        void pick(double at) {
            // Retain unrounded timing as well as the sixteenth grid.
            // In particular, a swung eighth is not a late sixteenth.
            int slot = int(std::floor(at + .5));
            if (!(mask & (1u << slot))) {
                mask |= 1u << slot;
                error += std::abs(at - slot);
            }
            if (std::abs(at - 4./3) < .19) thirds |= 1;
            if (std::abs(at - 8./3) < .19) thirds |= 2;
            ++picks;
        }
    };
    struct Phrase {
        double sustain = 0, bass = 0, density = 0, sync = 0, error = 0;
        int beats = 0, active = 0, down = 0, off = 0, straight = 0, full = 0;
        int early = 0, late = 0, gallop = 0, reverse = 0, swung = 0;
        int tails = 0, pitched = 0;
        bool valid = false, solo = false;
    };
    struct Choice {
        int style = -1, reason = ADListening;
        bool clear = false;
    };
    // At most four finished beats plus the next beat's early attack.
    std::array<Beat, 8> history{};
    Sound opening;
    double offset = 0, last = -16;
    int previous = -1, lastChange = -16;
    Choice match;
    Beat &beat(int index) {
        auto &b = history[index % history.size()];
        if (b.index != index) {
            b = {};
            b.index = index;
        }
        return b;
    }

    Phrase read(int end, int length, double gate, bool lead) const {
        Phrase p;
        Sound s;
        int notes = 0, inner = 0;
        for (int i = std::max(0, end - length); i < end; ++i) {
            const auto &b = history[i % history.size()];
            if (b.index != i || !b.sound.frames) continue;
            s.merge(b.sound);
            ++p.beats;
            p.active += b.picks > 0;
            p.tails += b.tails;
            p.pitched += b.pitched;
            notes += std::popcount(b.mask);
            inner += std::popcount(b.mask & 10u);
            p.down += b.mask & 1;
            p.off += (b.mask >> 2) & 1;
            p.early += (b.mask >> 1) & 1;
            p.late += (b.mask >> 3) & 1;
            p.straight += b.mask == 5;
            p.full += b.mask == 15;
            p.gallop += b.mask == 13;
            p.reverse += b.mask == 7;
            p.swung += (b.mask & 1) && (b.thirds & 2) && (b.picks == 2 || b.thirds == 3);
            p.error += b.error;
        }
        if (p.beats < 2 || p.active < std::min(3, p.beats) || notes < 3 ||
            s.power < s.frames * gate * gate * .04)
            return p;
        p.sustain = s.absolute * s.absolute / (s.frames * s.power + 1.e-18);
        p.bass = s.low / (s.spectrum + 1.e-18);
        p.density = double(notes) / p.beats;
        p.sync = double(inner) / notes;
        p.error /= notes;
        p.solo = lead || s.solo > s.frames / 4;
        // Several strings ringing together can trigger Smart's high
        // lead protection. A regular strum with no stable single pitch
        // can still establish a groove.
        if (p.tails >= 4 && p.pitched * 3 < p.tails && p.sustain > .44 && p.sync < .16 &&
            p.straight >= 2 && p.density >= 1.5)
            p.solo = false;
        p.valid = true;
        return p;
    }

    Choice classify(const Phrase &p, double bpm, int range) const {
        if (!p.valid) return {};
        const bool all = range == ADAllStyles, metal = range == ADMetalOnly;
        const bool tight = p.sustain < .37;
        const bool open = p.sustain > .465 || (p.density <= 2 && p.bass < .20 && p.sustain > .45);
        const bool low = p.bass > .19;
        // Smart can briefly hear the upper strings of a chord as a
        // melody. Let the chord support a later decision, but don't
        // change the accompaniment while a solo is in progress.
        if (p.solo && !(open && p.bass >= .10 && p.bass < .24 && p.density <= 2.75))
            return {};
        const int repeated = std::max(2, p.beats - 1);
        // Distinctive subdivisions outrank tone and tempo. Expect a
        // repeated shape, not one fast flourish at the end of a bar.
        if (all && p.down >= repeated &&
            (p.swung >= repeated || (match.style == Shuffle && p.swung >= 2)))
            return {Shuffle, ADSwing, p.swung >= 3};
        // With rapid picking the detector can merge two short notes.
        // A partial beat can corroborate two clean examples if every
        // inner stroke is on the same side of the eighth.
        if (p.error < .22 && p.gallop >= 2 && (p.gallop >= repeated ||
            (!p.early && p.late >= repeated && p.off >= repeated)))
            return {Gallop, ADForward, p.late >= 3};
        if (p.error < .22 && p.reverse >= 2 && (p.reverse >= repeated ||
            (!p.late && p.early >= repeated && p.off >= repeated)))
            return {ReverseGallop, ADReverse, p.early >= 3};
        if (all && p.off >= repeated && !p.down && p.sync < .2 && p.bass < .28)
            return {bpm < 105 ? Reggae : NewWave, ADOffbeats, false};
        if (all && p.sync >= .34 && !low && tight && p.density < 3.25)
            return {Funk, ADChops, false};
        // Do not accelerate the snare on the strength of a fast BPM
        // alone. Both of these changes also need another bar of proof.
        if (low && p.full >= repeated && p.density >= 3.75 && bpm >= 165 && p.error < .19)
            return {Blast, ADRapid, false};
        if (p.straight >= (open ? 2 : repeated) && p.density >= (open ? 1.5 : 2.) &&
            p.sync < .1 && p.error < .20) {
            if (bpm >= 172 && low && tight)
                return {Thrash, ADDrive, false};
            if (!metal && bpm >= 165 && !tight)
                return {Punk, ADDrive, false};
            if (bpm >= 128 && !open)
                return {British, ADStraight, false};
            if (!metal && open && !low)
                return {Rock, ADStraight, false};
        }
        if (!metal && open && p.bass < .11 && p.density < 2.5)
            return {Rock, ADOpenChords, false};
        // Once the player opens up, keep the backbeat of a heavy jam.
        // A lift out of half time needs room for the new snare.
        if (open && (p.density <= 2 || (p.density <= 2.75 && p.sustain >= .50))) {
            if (metal || match.style == Breakdown ||
                (match.style == Metalcore && match.reason == ADOpenChords))
                return {Metalcore, ADOpenChords, p.sustain > .50 && match.style == Breakdown};
            return {HardRock, ADOpenChords, false};
        }
        if (p.density >= 2.25 && (tight || p.full >= repeated)) {
            // A missed short stroke in a gallop shouldn't cancel the
            // whole pattern. Look for a sustained change in subdivision.
            if ((match.style == Gallop && p.gallop >= 2) ||
                (match.style == ReverseGallop && p.reverse >= 2))
                return match;
            bool driving = p.density >= 2.5 && p.sustain < .34;
            return {Metalcore, ADMutedRun, driving && match.style == Groove};
        }
        if (p.density <= 2 && (tight || (low && p.sustain < .43)))
            return {Breakdown, ADSpaced, false};
        if (p.density >= 2.25 || p.sync >= .28)
            return {Groove, ADPocket, false};
        if (!metal && !low && !tight)
            return {Rock, ADStraight, false};
        return {Groove, p.sync < .1 ? ADStraight : ADPocket, false};
    }

    bool accept(Choice c, int end) const {
        if (c.style < 0 || c.style == match.style) return false;
        bool extreme = c.style == Blast || c.style == Thrash;
        if (match.style < 0 && !extreme) return true;
        if (end < lastChange + 8) return false;
        return c.clear || previous == c.style;
    }

  public:
    // The ordinary pulse fitter cannot distinguish a slow gallop from
    // a twice-as-fast pattern of quarters and eighths. Test the repeated
    // spacing only at initial lock. Never move an established clock.
    static double openingTempo(const double *at, int count, double bpm, int range) {
        if (count < 6 || count > 10) return bpm;
        auto fits = [&](double unit, int repeat, int longGap) {
            for (int i = 1; i < count; ++i) {
                double expected = (i - 1) % repeat == longGap ? 2 * unit : unit;
                if (std::abs(at[i] - at[i-1] - expected) > std::min(.030, .24 * unit))
                    return false;
            }
            return true;
        };
        if (bpm >= 150 && (fits(30 / bpm, 3, 0) || fits(30 / bpm, 3, 2)))
            return bpm * .5;
        if (range == ADAllStyles) {
            // A long-short pair is two parts of a triplet followed by
            // one. Equally spaced picks by themselves cannot show swing.
            for (double tempo : {bpm * 2 / 3, bpm * 4 / 3})
                if (tempo >= 75 && tempo <= 220 && fits(20 / tempo, 2, 0))
                    return tempo;
        }
        return bpm;
    }
    static bool allowed(int style, int range) {
        if (style == Chugs || style < 0 || style >= StyleCount) return false;
        return range == ADAllStyles || style <= (range == ADMetalOnly ? ReverseGallop : Punk);
    }
    int reason() const { return match.reason; }
    void warming(float x, float low, float power) { opening.add(x, low, power, false); }
    void sample(int index, float x, float low, float power, bool lead) {
        beat(index).sound.add(x, low, power, lead);
    }
    void tail(int index, bool pitched) {
        auto &b = beat(index);
        ++b.tails;
        b.pitched += pitched;
    }
    void attack(double position) {
        // A player can sit ahead of or behind a locked snare. Track
        // that offset for interpreting subdivisions ONLY. Reject large
        // residuals (swing, pickups) and forget it after a gap.
        if (position - last > 5) offset = 0;
        last = position;
        double relative = position - offset;
        int index = int(std::round(relative));
        if (index < 0) return;
        double residual = relative - index;
        if (std::abs(residual) < .31)
            offset = std::remainder(offset + .32 * residual, 4.);
        beat(index / 4).pick(relative - (index / 4) * 4);
    }
    // Project the picks heard while learning tempo onto the new clock.
    // Before lock there is only one envelope, so share its mean level
    // across those beats. Never scan or replay a buffer of audio.
    int seed(const double *times, int count, double origin, double tick, double at,
             double bpm, int range, double gate) {
        int end = int((at + .5) / 4);
        int first = std::max(0, end - 4);
        for (int i = 0; i < count; ++i) {
            double pos = (times[i] - origin) / tick;
            if (pos >= 4 * first - .5) attack(pos);
        }
        if (end < 1 || !opening.frames) return Groove;
        int n = end - first;
        for (int i = first; i < end; ++i) {
            beat(i).sound = {opening.absolute/n, opening.power/n, opening.low/n, opening.spectrum/n,
                             opening.frames/n, 0};
        }
        auto p = read(end, 4, gate, false);
        if (p.beats >= 3) {
            auto c = classify(p, bpm, range);
            if (accept(c, end)) match = c;
        }
        return match.style >= 0 ? match.style : Groove;
    }
    // Check the first three beats for a useful visual cue. Recheck the
    // whole bar before committing, so a solo or rest can still cancel it.
    int forecast(int end, double bpm, int range, double gate, bool lead, int current) const {
        auto p = read(end - 1, 3, gate, lead);
        auto c = classify(p, bpm, range);
        const bool partial = (c.style == Gallop && p.gallop < 3) ||
                             (c.style == ReverseGallop && p.reverse < 3);
        return !p.solo && !partial && c.style != current && accept(c, end) ? c.style : -1;
    }
    int downbeat(int end, double bpm, int range, double gate, bool lead, int current) {
        if (!end) return current;
        auto p = read(end, 4, gate, lead);
        auto c = p.beats >= 3 ? classify(p, bpm, range) : Choice{};
        if (!p.solo && accept(c, end)) {
            if (match.style >= 0) lastChange = end;
            match = c;
        }
        previous = p.solo && c.reason != ADOpenChords ? -1 : c.style;
        if (match.style >= 0) return match.style;
        return allowed(current, range) ? current : Groove;
    }
};
} // namespace ad
