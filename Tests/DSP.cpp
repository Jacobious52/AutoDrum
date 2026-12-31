#include "Jam.hpp"
#include <cstdio>
#include <random>
#include <chrono>
#include <cassert>
#include <string>
#include <numeric>
using namespace ad;
struct Events : Observer {
    std::vector<Hit> hits;
    void note(Hit hit) override { hits.push_back(hit); }
    int count(int drum) const {
        return std::count_if(hits.begin(), hits.end(), [=](Hit h) { return h.drum == drum; });
    }
};
static Kit kit;
static int failures = 0;
#define CHECK(condition)                                                                               \
    do {                                                                                               \
        if (!(condition)) {                                                                            \
            printf("FAIL %d %s\n", __LINE__, #condition);                                              \
            failures++;                                                                                \
        }                                                                                              \
    } while (0)
static float render(Jam &j, float x) {
    float l, r, dl, dr;
    j.render(x, l, r, dl, dr);
    assert(std::isfinite(l) && std::isfinite(r) && std::abs(l) <= .941f && std::abs(r) <= .941f);
    return std::max(std::abs(l), std::abs(r));
}
static void chugs(int rate, double bpm, int division, bool sustained = false, float level = .19f) {
    Jam j;
    Events observed;
    j.reset(rate, nullptr, &observed);
    auto p = defaults;
    // Also exercise the original free-follow mode and its automatic stop.
    p.lockTempo = 0;
    p.pedal = 0;
    p.monitor = 0;
    p.bpm = 140;
    j.set(p);
    int n = 20;
    double dt = 60 / (bpm * division);
    std::mt19937 rng(541);
    std::normal_distribution<float> noise;
    double onset = 0, freq = 0, peak = 0, old = 0;
    std::vector<double> starts;
    for (int i = 0; i < rate * n * dt; ++i) {
        double t = i / double(rate);
        if (t >= dt * starts.size()) {
            onset = t;
            starts.push_back(t);
            freq = 55 * std::pow(2., int(rng() % 6) / 12.);
            peak = level * (.37 + (rng() % 100) * .0063);
        }
        double a = t - onset;
        double phase = 2 * M_PI * a * freq;
        double body = std::sin(phase) + .34 * std::sin(phase * 2.01) + .22 * std::sin(phase * 3.01) +
                      .15 * std::sin(phase * 5.02);
        double pick = .25 * noise(rng) * std::exp(-440 * a);
        double sound = peak * (body * std::exp(-(sustained ? 4 : 28) * a) + pick);
        old = .35 * old + .65 * sound;
        render(j, old + .0011 * noise(rng) + .002 * std::sin(t * 60 * 2 * M_PI));
    }
    int good = 0;
    double worst = 0;
    for (auto h : observed.hits)
        if (h.drum == Kick) {
            double stamp = h.frame / double(rate);
            double delta = stamp - std::round(stamp / dt) * dt;
            if (std::abs(delta) < .009)
                good++;
            worst = std::max(worst, std::abs(delta) * 1e3);
        }
    printf("%d Hz %g BPM 1/%d %s %.2f: matched %d/%d, %d total, worst %.2f ms, tracked %.1f BPM\n",
           rate, bpm, division * 4, sustained ? "ring" : "mute", level, good, n, observed.count(Kick),
           worst, j.view.bpm);
    CHECK(good == n);
    CHECK(observed.count(Kick) == n);
    CHECK(std::abs(j.view.bpm - bpm) < 1.1 || std::abs(j.view.bpm * 2 - bpm) < 1.1 ||
          std::abs(j.view.bpm * .5 - bpm) < 1.1);
    for (int i = 0; i < rate; ++i)
        render(j, 0);
    CHECK(j.view.phase == Waiting);
}
int main() {
    CHECK(kit.load("Resources/Forge.adk"));
    for (int sr : {44100, 48000, 96000}) {
        chugs(sr, 140, 2);
        chugs(sr, 180, 4);
        chugs(sr, 215, 4);
        chugs(sr, 110, 2, true);
        chugs(sr, 120, 2, false, .055f);
    }
    Jam j;
    Events observer;
    j.reset(48000, &kit, &observer);
    auto p = defaults;
    p.monitor = 0;
    j.set(p);
    std::mt19937 rng(552);
    std::normal_distribution<float> noise;
    for (int i = 0; i < 48000 * 3; ++i)
        CHECK(render(j, .0009 * noise(rng) + .003 * std::cos(2 * M_PI * i / 800)) == 0);
    CHECK(observer.hits.empty());
    for (int i = 0; i < 48000 * 3; ++i) {
        double t = i / 48000.;
        render(j, .21 * std::sin(2 * M_PI * 82 * t) * std::exp(-t));
    }
    CHECK(observer.count(Kick) == 1);
    for (int d = 0; d < Count; ++d) {
        j.reset(48000, &kit, nullptr);
        j.set(p);
        j.strike(d);
        float peak = 0;
        for (int i = 0; i < 2400; ++i)
            peak = std::max(peak, render(j, 0));
        CHECK(peak > .01);
    }
    auto start = std::chrono::steady_clock::now();
    float maximum = 0;
    for (int style = 0; style < StyleCount; style++) {
        Events e;
        j.reset(48000, &kit, &e, true);
        p.style = style;
        p.pedal = 2;
        p.fills = 1;
        p.bpm = 180;
        j.set(p);
        for (int i = 0; i < 48000 * 12; i++)
            maximum = std::max(maximum, render(j, 0));
        CHECK(e.count(Kick) > 40);
        if (style == Chugs)
            CHECK(int(e.hits.size()) == e.count(Kick));
        else {
            CHECK(e.count(Snare) > 0);
            CHECK(e.count(Floor) > 0);
        }
    }
    auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    printf("%d s of preview rendered in %.3fs, peak %.3f, failures %d\n", 12 * StyleCount, elapsed, maximum, failures);
    return failures != 0;
}
