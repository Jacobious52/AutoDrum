#include "Take.hpp"
#include <cassert>
#include <filesystem>
#include <cstdio>
#include <cmath>
#include <thread>
using namespace ad;
static void clocks(double inputRate, double outputRate, int inFrames, int outFrames, double drift) {
    auto p = std::make_unique<Pipe>();
    p->reset(inputRate, outputRate, inFrames);
    std::array<Stereo, 1024> data;
    std::array<float, 1024> l, r;
    int total = 0, missed = 0, clicks = 0;
    auto last = 0.f;
    int64_t source = 0, dest = 0;
    double dtIn = 1 / (inputRate * (1 + drift * 1e-6)), dtOut = 1 / outputRate;
    for (; dest * dtOut < 30.; dest += outFrames) {
        while (source * dtIn <= (dest + .4 * outFrames) * dtOut) {
            for (int j = 0; j < inFrames; ++j) {
                float x = float(std::sin(2 * M_PI * 100 * source * dtIn));
                data[j] = {x, -x};
                source++;
            }
            assert(p->send(data.data(), inFrames));
        }
        if (!p->receive(l.data(), r.data(), outFrames))
            missed++;
        for (int j = 0; j < outFrames; j++) {
            if (std::abs(l[j] - last) > .025)
                ++clicks;
            assert(std::isfinite(l[j]) && l[j] == -r[j]);
            last = l[j];
            if (std::abs(l[j]) > .01)
                total++;
        }
    }
    printf("Split %.0f/%d → %.0f/%d, drift %.0f ppm: %d discontinuities %d underruns\n", inputRate,
           inFrames, outputRate, outFrames, drift, clicks, missed);
    assert(total > outputRate * 28);
    assert(clicks < 2 && missed == 0);
}
static void takeTest() {
    auto t = std::make_unique<Take>();
    std::string dir = ".build/test-take-" +
                      std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    std::filesystem::create_directories(dir);
    assert(t->start(dir, 48000, 137));
    for (int i = 0; i < 48000; i += 128) {
        t->begin(i + 19877);
        for (int j = 0; j < 128; ++j) {
            if ((i + j) % 12000 == 0)
                t->note({i + j + 19877, 0, 106});
            float x = (i + j) / 48000.f;
            t->frame({x, -x, x / 2});
        }
        t->end();
    }
    assert(t->stop());
    assert(t->length == 48000);
    assert(std::filesystem::file_size(dir + "/Guitar.wav") == 144044);
    assert(std::filesystem::file_size(dir + "/Drums.wav") == 288044);
    assert(std::filesystem::file_size(dir + "/Drums.mid") > 64);
    assert(!t->start(dir, 48000, 137)); // guard against overwriting a take
    printf("24-bit recording and MIDI: %s\n", dir.c_str());
}
int main() {
    takeTest();
    for (double drift : {-130., 0., 135.}) {
        clocks(48000, 48000, 128, 128, drift);
        clocks(48000, 48000, 128, 512, drift);
        clocks(48000, 48000, 512, 64, drift);
        clocks(48000, 44100, 128, 128, drift);
        clocks(44100, 48000, 256, 256, drift);
        clocks(96000, 48000, 128, 128, drift);
    }
}
