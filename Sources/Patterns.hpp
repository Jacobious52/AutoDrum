#pragma once
#include "Jam.hpp"

namespace ad::patterns {
// Four beats, read left to right. In Shuffle each beat has three equal
// pulses. A malformed score fails at compile time, before the audio thread.
template <size_t N>
consteval uint16_t kicks(const char (&score)[N]) {
    static_assert(N == 20 || N == 16);
    constexpr int perBeat = (N - 4) / 4;
    uint16_t mask = 0;
    int slot = 0;
    for (size_t j = 0; j < N - 1; ++j) {
        if ((j + 1) % (perBeat + 1) == 0) {
            if (score[j] != ' ') throw "Missing beat separator";
            continue;
        }
        if (score[j] == 'x') mask |= uint16_t(1 << slot);
        else if (score[j] != '.') throw "Unknown kick marker";
        ++slot;
    }
    return mask;
}

struct Feet {
    // Opening bar, response, development and turnaround. The last two
    // phrases are lighter alternatives under sustained leads in Smart mode.
    uint16_t bars[4], lead[2];
};

inline constexpr Feet parts[] = {
    {{kicks("x.xx .x.. x.x. .x.."), kicks("x.xx .x.. x.x. .x.x"),
      kicks("xx.x ..x. xx.x ..x."), kicks("x.xx .xx. x..x ....")}, {}}, // Metalcore
    {{kicks("x... ..x. ..x. ...."), kicks("x..x .... ..x. ..x."),
      kicks("x... .xx. ..x. ...."), kicks("x... ..x. ..xx ....")}, {}}, // Breakdown
    {{kicks("x... x... x... x..."), kicks("xx.. x... x... xx.."),
      kicks("x... xx.. x... x..."), kicks("x... x... xx.. x..x")}, {}}, // Thrash
    {{kicks("x.x. x.x. x.x. x.x."), kicks("x.x. x.x. x.x. x.xx"),
      kicks("x.x. x.xx x.x. x.x."), kicks("x.x. x.x. x.x. x...")}, {}}, // Blast
    {{kicks("x... ..xx x... ..x."), kicks("x..x ..x. x..x ...."),
      kicks("x... ..x. x.x. ...x"), kicks("x..x ...x x... ..x.")}, {}}, // Groove
    {{kicks("x.xx .x.. x.x. .x.."), kicks("x.xx .x.. x.x. .x.x"),
      kicks("xx.x ..x. xx.x ..x."), kicks("x.xx .xx. x..x ....")}, {}}, // Kicks only
    {{kicks("x.x. ..x. x.xx ..x."), kicks("x.xx ..x. x.x. ..xx"),
      kicks("x.x. ..xx x.x. ..x."), kicks("x.xx ..x. x.xx ...x")},
     {kicks("x... ..x. x.x. ...."), kicks("x.x. .... x... ..x.")}}, // British metal
    {{kicks("x.xx x.xx x.xx x.xx"), kicks("x.xx x.xx x.xx x.xx"),
      kicks("x.xx x.xx x.xx x.xx"), kicks("x.xx x.xx x.xx x.x.")},
     {kicks("x.xx .... x.xx ...."), kicks("x... ..xx x... ..xx")}}, // Gallop
    {{kicks("xxx. xxx. xxx. xxx."), kicks("xxx. xxx. xxx. xxx."),
      kicks("xxx. xxx. xxx. xxx."), kicks("xxx. xxx. xxx. x.x.")},
     {kicks("xxx. .... xxx. ...."), kicks("x... .xx. x... .xx.")}}, // Reverse gallop
    {{kicks("x... .... x.x. ...."), kicks("x... ..x. x... ...."),
      kicks("x... .... x.x. ...."), kicks("x... ..x. x... ..x.")},
     {kicks("x... .... x... ...."), kicks("x... .... x.x. ....")}}, // Classic rock
    {{kicks("x..x ..x. x... ..x."), kicks("x... ..x. xx.. ...."),
      kicks("x..x ..x. x.x. ..x."), kicks("x... .x.. x..x ....")},
     {kicks("x... ..x. x... ...."), kicks("x..x .... x... ..x.")}}, // Hard rock
    {{kicks("x.x. ..x. x.x. ..x."), kicks("x.x. ..x. x... ..x."),
      kicks("x.x. ..x. x.x. ..x."), kicks("x.x. ..x. x.x. ....")},
     {kicks("x... ..x. x... ..x."), kicks("x.x. .... x... ..x.")}}, // Punk
    {{kicks("x... x... x... x..."), kicks("x... x... x... x..."),
      kicks("x... x... x... x..."), kicks("x... x... x... x..x")},
     {kicks("x... x... x... x..."), kicks("x... x... x... x...")}}, // New wave
    {{kicks("x..x ..x. ..x. .x.."), kicks("x... ..x. .x.. ..x."),
      kicks("x..x ..x. ..xx ...."), kicks("x... ...x x.x. .x..")},
     {kicks("x... ..x. ..x. ...."), kicks("x... ...x x... ..x.")}}, // Funk
    {{kicks("x.. ..x x.. ..."), kicks("x.. ... x.x ..."),
      kicks("x.. ..x x.. ..x"), kicks("x.. ... x.x ..x")},
     {kicks("x.. ... x.. ..."), kicks("x.. ..x x.. ...")}}, // Blues shuffle
    {{kicks(".... .... x... ...."), kicks(".... .... x... ..x."),
      kicks(".... .... x... ...."), kicks(".... ..x. x... ....")},
     {kicks(".... .... x... ...."), kicks(".... .... x... ..x.")}}, // Reggae
};
static_assert(std::size(parts) == StyleCount);

inline bool foot(int style, int pulse, int bar, bool lead) {
    const auto &part = parts[style];
    const uint16_t mask = lead ? part.lead[bar % 2] : part.bars[bar % 4];
    return (mask & (1 << pulse)) != 0;
}

struct Hands {
    int cymbal = -1;
    float accent = 1;
    bool snare = false, ghost = false;
    int tom = -1;
};

// One stroke per hand. Ghost notes and tom responses share the snare
// hand. The other hand can move between the hats, ride, bell and crashes.
inline Hands hands(int style, int i, int bar, bool lead, float energy) {
    const bool triplets = style == Shuffle;
    const int beat = i / (triplets ? 3 : 4);
    const int sub = i % (triplets ? 3 : 4);
    const bool down = sub == 0, off = sub == 2;
    const bool answer = (bar & 1) != 0, open = (bar & 4) != 0;
    Hands h;
    h.snare = down && (beat == 1 || beat == 3);
    h.accent = down ? .94f : .73f;
    switch (style) {
    case British:
        if (down || off)
            h.cymbal = down && (beat == 0 || beat == 2) && !lead ? Bell : Ride;
        if (!lead && open && down) h.cymbal = Open;
        if (i == 14 && answer && !lead) h.cymbal = Crash;
        break;
    case Gallop:
        if (down || off)
            h.cymbal = lead || open ? Ride : down ? Open : Hat;
        if (answer && i == 8) h.cymbal = Bell;
        h.accent = down ? .96f : .62f;
        break;
    case ReverseGallop:
        if (down) h.cymbal = beat % 2 == 0 ? Bell : Ride;
        if (off && (!lead || answer)) h.cymbal = open ? Open : Ride;
        if (i == 14 && answer && !lead) h.cymbal = China;
        h.accent = down ? .80f : .94f;
        break;
    case Rock:
        if (down || off)
            h.cymbal = open || lead ? Ride : (i == 14 && answer ? Open : Hat);
        if (energy > .7f && answer && i == 11) h.ghost = true;
        break;
    case HardRock:
        if (down) h.cymbal = lead ? Ride : (open && !h.snare ? Crash : Open);
        if (off && answer && energy > .54f) h.cymbal = lead ? Hat : Open;
        if (i == 10 && !answer && !lead) h.tom = Floor;
        break;
    case Punk:
        if (down || off) h.cymbal = lead ? Ride : down || (answer && i == 14) ? Open : Hat;
        if (!lead && i == 6 && bar % 4 == 2) h.cymbal = Crash;
        if (i == 15 && answer && energy > .55f) h.ghost = true;
        break;
    case NewWave:
        if (down || off) {
            h.cymbal = off ? Open : Hat;
            h.accent = off ? .94f : .58f;
        }
        if (answer && !lead && i == 10) h.tom = Mid;
        if (answer && !lead && i == 11) h.tom = Floor;
        break;
    case Funk:
        if (down || off || (!lead && energy >= .28f && (i + bar) % 8 != 3)) {
            h.cymbal = (i == 14 && answer) || (i == 6 && open) ? Open : Hat;
            h.accent = down ? .80f : off ? .73f : .48f;
        }
        h.ghost = energy > .19f && (i == 3 || i == 7 || i == (answer ? 15 : 10));
        break;
    case Shuffle:
        if (down || off) {
            h.cymbal = open && !lead ? Hat : down && beat == 2 && answer ? Bell : Ride;
            h.accent = down ? .91f : .66f;
        }
        h.ghost = !lead && (i == 5 || (i == 11 && answer)) && energy > .4f;
        break;
    case Reggae:
        h.snare = i == 8;
        if (down || off) {
            h.cymbal = off && (answer || beat == 1) ? Open : Hat;
            h.accent = off ? .95f : .49f;
        }
        if (!lead && i == 15 && answer && energy > .55f) h.tom = High;
        break;
    default:
        break;
    }
    return h;
}
} // namespace ad::patterns
