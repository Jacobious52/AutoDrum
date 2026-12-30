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
    p.monitor = 0;
    p.drums = argc > 2 ? atof(argv[2]) : 1;
    p.punch = argc > 3 ? atof(argv[3]) : .60;
    jam.set(p);
    std::ofstream out(".build/listen.pcm", std::ios::binary);
    double power = 0;
    float peak = 0;
    for (int i = 0; i < 48000 * 7; i++) {
        float x[2], a, b;
        jam.render(0, x[0], x[1], a, b);
        out.write((char *)x, sizeof x);
        for (auto s : x) {
            assert(std::abs(s) <= .95);
            peak = std::max(peak, std::abs(s));
            power += s * s;
        }
    }
    printf("Preview peak %.2f dB, RMS %.2f dB\n", 20 * log10(peak), 10 * log10(power / (48000 * 14)));
}
