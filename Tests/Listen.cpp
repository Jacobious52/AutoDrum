#include "Jam.hpp"
#include <cstdio>
#include <cassert>
#include <fstream>
using namespace ad;
int main(int argc, char **argv) {
    Kit kit;
    if (!kit.load("Resources/Forge.adk"))
        return 2;
    Jam jam;
    jam.reset(48000, &kit, nullptr, true);
    auto p = defaults;
    p.style = argc > 1 ? atoi(argv[1]) : 0;
    if (p.style < 0 || p.style >= StyleCount) return 2;
    p.monitor = 0;
    p.drums = argc > 2 ? atof(argv[2]) : 1;
    p.punch = argc > 3 ? atof(argv[3]) : .60;
    p.bpm = argc > 4 ? clamp(atof(argv[4]), 37.5, 260.) : 140.;
    p.pedal = argc > 5 ? atoi(argv[5]) : Smart;
    const int bars = argc > 6 ? clamp(atoi(argv[6]), 1, 32) : 0;
    const int frames = bars ? int(std::round(48000. * bars * 240 / p.bpm)) : 48000 * 7;
    jam.set(p);
    std::ofstream out(argc > 7 ? argv[7] : ".build/listen.pcm", std::ios::binary);
    if (!out) return 2;
    double power = 0;
    float peak = 0;
    for (int i = 0; i < frames; i++) {
        float x[2], a, b;
        jam.render(0, x[0], x[1], a, b);
        out.write((char *)x, sizeof x);
        for (auto s : x) {
            assert(std::abs(s) <= .95);
            peak = std::max(peak, std::abs(s));
            power += s * s;
        }
    }
    printf("Style %d at %.1f BPM, peak %.2f dB, RMS %.2f dB\n", p.style, p.bpm,
           20 * log10(peak), 10 * log10(power / (frames * 2.)));
}
