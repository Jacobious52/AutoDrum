#include "Jam.hpp"
#include <cassert>
#include <cstdio>

using namespace ad;

static void wetReturn(const Kit &kit) {
    Jam dry, wet;
    dry.reset(48000, &kit, nullptr);
    wet.reset(48000, &kit, nullptr);
    auto p = defaults;
    p.drums = 3.7f;
    p.monitor = 0;
    dry.set(p);
    p.monitor = 3;
    p.guitar = .5f;
    wet.set(p);
    for (int i = 0; i < 90000; ++i) {
        if (i == 20000) {
            p.guitar = .125f;
            wet.set(p);
        }
        float x = i > 30000 && i % 11000 < 1100 ? .14f * std::sin(.022f * i) : 0;
        float l, r, dl, dr, wl, wr, a, b;
        dry.render(x, l, r, dl, dr, .2f, -.3f);
        wet.render(x, wl, wr, a, b, .2f, -.3f);
        assert(l == dl && r == dr);               // Direct mode never adds guitar.
        assert(a == dl && b == dr);               // Only drums reach the stem.
        assert(wet.view.picks == dry.view.picks);  // Only dry input can trigger kicks.
        assert(wet.view.hits[Kick] == dry.view.hits[Kick]);
        if (i == 10000 || i == 28000) {
            assert(wet.view.picks == 0);
            assert(std::abs(wl - .2f * p.guitar) < .00001f);
            assert(std::abs(wr + .3f * p.guitar) < .00001f);
        }
    }
    assert(wet.view.picks > 3);
    puts("Stereo wet level, dry detection and isolated drum recording passed.");
}

static double preview(const Kit &kit, float level, float punch, int style, int rate, bool stress = false) {
    Jam jam;
    jam.reset(rate, &kit, nullptr, true);
    auto p = defaults;
    p.style = style;
    p.punch = punch;
    p.drums = level;
    p.monitor = 0;
    if (stress) {
        p.kick = p.snare = p.toms = p.cymbals = 1.5f;
        p.bpm = 240;
        p.pedal = 2;
        p.energy = p.fills = 1;
    }
    jam.set(p);
    double power = 0;
    for (int i = 0; i < 4 * rate; ++i) {
        float l, r, dl, dr;
        jam.render(0, l, r, dl, dr);
        assert(l == dl && r == dr); // Same protected signal in the drum stem.
        assert(std::abs(l) < .80f && std::abs(r) < .80f);
        power += l * l + r * r;
    }
    return std::sqrt(power / (8 * rate));
}

static double attack(const Kit &kit, int drum, float punch) {
    Jam jam;
    jam.reset(48000, &kit, nullptr);
    auto p = defaults;
    p.drums = .5f;
    p.monitor = 0;
    p.punch = punch;
    jam.set(p);
    jam.strike(drum);
    double power = 0;
    for (int i = 0; i < 960; ++i) {
        float l, r, dl, dr;
        jam.render(0, l, r, dl, dr);
        power += l * l + r * r;
    }
    return std::sqrt(power / 1920);
}

int main() {
    Kit kit;
    assert(kit.load("Resources/Forge.adk"));
    wetReturn(kit);
    for (int drum = 0; drum < Count; ++drum) {
        double base = attack(kit, drum, 0);
        double hit = attack(kit, drum, 1);
        assert(base > 0);
        if (drum == Kick || drum == Snare || (drum >= High && drum <= Floor)) {
            printf("Note %d, first 20 ms: %+.2f dB\n", notes[drum], 20 * log10(hit / base));
            assert(hit > 1.20 * base);
        } else {
            assert(hit == base); // No cymbal processing by Punch.
        }
    }
    assert(preview(kit, 0, 1, Metalcore, 48000) == 0);
    for (int i = 0; i < StyleCount; ++i) {
        double base = preview(kit, 1, 0, i, 48000);
        double louder = preview(kit, 2, .6, i, 48000);
        double maximum = preview(kit, 4, .6, i, 48000);
        printf("Style %d, RMS vs unity: %+.2f and %+.2f dB\n", i, 20 * log10(louder / base),
               20 * log10(maximum / base));
        assert(louder > 1.50 * base && maximum > 1.10 * louder);
        for (int rate : {44100,48000,96000})
            assert(preview(kit, 4, 1, i, rate, true) > 0);
    }
}
