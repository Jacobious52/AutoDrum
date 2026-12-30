// Use the production callback with synthetic planes. No HAL units or
// physical devices are opened, including when testing split monitoring.
#include "Audio.cpp"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <limits>

constexpr auto model = "Resources/5153.nam";
constexpr auto cabinets = "Resources/Cabinets.fir";

static float signal(int sample, double rate) {
    const double time = sample / rate;
    if (time < .05 || time >= .70)
        return 0;
    const double t = std::fmod(time, .135);
    return float((.19 * std::sin(2 * M_PI * 103 * t) + .07 * std::sin(2 * M_PI * 307 * t)) *
                 std::exp(-25 * t));
}

static void conversions(int rate, bool lite) {
    const int n = int(1.2 * rate);
    std::vector<float> in(n), out(n), ref(n);
    for (int i = 0; i < n; ++i)
        in[i] = signal(i, rate);
    in[1000] = std::numeric_limits<float>::quiet_NaN();
    in[1500] = std::numeric_limits<float>::infinity();
    Amp amp;
    assert(amp.prepare(model, cabinets, rate, 0, lite));
    amp.process(in.data(), ref.data(), n, defaults);
    assert(amp.prepare(model, cabinets, rate, 0, lite));
    int start = 0;
    const auto begin = std::chrono::steady_clock::now();
    while (start < n) {
        for (int len : {1, 7, 64, 255, 256, 509, 1024, 128}) {
            len = std::min(n - start, len);
            amp.process(in.data() + start, out.data() + start, len, defaults);
            start += len;
        }
    }
    double cost = std::chrono::duration<double>(std::chrono::steady_clock::now() - begin).count();
    double power = 0, difference = 0;
    for (int i = 0; i < n; ++i) {
        assert(std::isfinite(out[i]) && std::abs(out[i]) < 1.2f);
        power += out[i] * out[i];
        difference += (ref[i] - out[i]) * (ref[i] - out[i]);
        if (i < int(.025 * rate) || i > int(1.16 * rate))
            assert(std::abs(out[i]) < .001f);
    }
    const double rms = std::sqrt(power / n);
    printf("NAM A2%s %d Hz: %.2f%% realtime, RMS %.4f, block difference %.8f\n",
           lite ? " Lite" : "", rate, 100 * cost / 1.2, rms, std::sqrt(difference / n));
    assert(rms > .018 && rms < .4);
    assert(std::sqrt(difference / n) < .0001);
}

static void stockRig() {
    // Exercise the shipped settings and files, including two different pick
    // strengths, a held note, then a quiet string just under the gate.
    constexpr int rate = 48000;
    std::vector<float> dry(rate);
    for (int i = 0; i < rate; ++i) {
        float level = i < 6000 ? .025f : i < 24000 ? .22f : .0003f;
        dry[i] = level * float(std::sin(i * (2 * M_PI * 90 / rate)));
    }
    auto render = [&](int cab, bool lite, ADParams p) {
        Amp amp;
        assert(amp.prepare(model, cabinets, rate, cab, lite));
        std::vector<float> out(rate);
        amp.process(dry.data(), out.data(), rate, p);
        for (auto value : out)
            assert(std::isfinite(value) && std::abs(value) < .94f);
        return out;
    };
    auto rms = [](const std::vector<float> &out, int begin, int end) {
        double sum = 0;
        for (int i = begin; i < end; ++i)
            sum += out[i] * out[i];
        return std::sqrt(sum / (end - begin));
    };
    const auto stock = render(0, false, defaults);
    const double soft = rms(stock, 2400, 5600), loud = rms(stock, 12000, 24000);
    assert(loud > soft && soft > .01);
    assert(rms(stock, 44000, 48000) < .0001);
    auto checkDifferent = [&](std::vector<float> out) {
        // An inert cabinet switch or Lite toggle must fail this check.
        double level = rms(out, 12000, 24000);
        assert(level > loud * .5 && level < loud * 2);
        for (int i = 0; i < rate; ++i)
            out[i] -= stock[i];
        assert(rms(out, 12000, 24000) > .001);
    };
    checkDifferent(render(1, false, defaults));
    checkDifferent(render(2, false, defaults));
    checkDifferent(render(0, true, defaults));
    auto p = defaults;
    p.ampPresence = 7;
    checkDifferent(render(0, false, p));
    p = defaults;
    p.ampDrive = -12;
    assert(rms(render(0, false, p), 2400, 5600) < soft);
    p = defaults;
    p.ampGate = -80;
    assert(rms(render(0, false, p), 44000, 48000) > .001);
    printf("Boosted 5153: soft %.4f, loud %.4f RMS. Three cabs, Lite, gain, presence and gate passed.\n",
           soft, loud);
}

static void callback() {
    auto ptr = std::make_unique<Audio>();
    auto &a = *ptr;
    assert(a.kit.load("Resources/Forge.adk"));
    a.live = true;
    a.sr = 48000;
    a.hostTicksPerFrame = AudioGetHostClockFrequency() / a.sr;
    unsigned picks = 0;
    for (int source : {1, 2, 3}) {
        for (int monitor : {0, 1, 2, 3}) {
            for (int channels : {1, 2, 3}) {
                if (channels == 1 && (source == 3 || monitor == 3))
                    continue;
                a.route = {channels == 1 ? -1 : 1, channels == 3, false};
                assert(a.route.count() == channels);
                a.jam.reset(a.sr, &a.kit, &a);
                assert(a.amp.prepare(model, cabinets, a.sr, 1, false));
                a.ampTail = 0;
                a.stats.reset();
                auto p = defaults;
                p.monitor = monitor;
                p.clipGuitar = source;
                p.drums = 0;
                p.guitar = .44f;
                a.apply(p);
                a.clip.start(.5f, .2f, source);
                // A monitor/source edit during the clip must not change
                // the selected file track, even if the preview was Auto.
                p.clipGuitar = source == 1 ? 2 : 1;
                a.apply(p);
                float peak = 0;
                for (int start = 0; start < 24576; start += 128) {
                    float l[128], r[128];
                    for (int i = 0; i < 128; ++i) {
                        a.raw[i] = signal(start + i, a.sr);
                        a.wetL[i] = .32f;
                        a.wetR[i] = -.27f;
                    }
                    a.process(128, l, r);
                    ADClipBlock b;
                    assert(a.clip.read(b) && b.count == 128 && b.first == unsigned(start));
                    for (int i = 0; i < 128; ++i) {
                        float right = channels == 3 ? -.27f : .32f;
                        float g = source == 1 ? a.raw[i] : source == 2 ? a.modeled[i] : .32f;
                        assert(b.samples[2*i] == .5f * g);
                        assert(b.samples[2*i + 1] == .5f * (source == 3 ? right : g));
                        peak = std::max(peak, std::abs(g));
                        if (monitor == 0)
                            assert(l[i] == 0 && r[i] == 0);
                        if (start > 4000 && monitor > 0) {
                            float x = monitor == 1 ? a.raw[i] : monitor == 2 ? a.modeled[i] : .32f;
                            assert(std::abs(l[i] - p.guitar * x) < .00003f);
                            assert(std::abs(r[i] - p.guitar * (monitor == 3 ? right : x)) < .00003f);
                        }
                    }
                }
                a.clip.stop();
                assert(peak > .05 && !a.clip.lost);
                assert(a.jam.view.picks >= 3);
                if (!picks)
                    picks = a.jam.view.picks;
                assert(picks == a.jam.view.picks);
            }
        }
    }
    puts("Independent live and MP4 sources, mono and stereo returns, dry-only detection passed.");
}

int main() {
    Channels c;
    assert(c.valid(0, 1) && !c.valid(1, 1));
    c.fxFirst = 1;
    assert(c.valid(0, 2) && !c.valid(1, 2));
    c.fxStereo = true;
    assert(!c.valid(0, 2) && c.valid(0, 3) && !c.valid(2, 3));
    assert((c.map(0) == std::array<int32_t, 3>{0, 1, 2}));
    assert((c.speakers(2, 4) == std::vector<int32_t>{-1, -1, 0, 1}));
    assert(c.speakers(3, 4).empty() && c.speakers(0, 0).empty());
    c.monoOutput = true;
    assert((c.speakers(3, 4) == std::vector<int32_t>{-1, -1, -1, 0}));
    assert((c.speakers(0, 1) == std::vector<int32_t>{0}));
    Amp amp;
    assert(!amp.prepare(model, cabinets, 48000, 4, false));
    assert(!amp.prepare(model, cabinets, 0, 1, false));
    assert(!amp.prepare("missing.nam", cabinets, 48000, 0, false));
    for (int rate : {16000, 44100, 48000, 88200, 96000, 176400, 192000})
        conversions(rate, false);
    conversions(48000, true);
    stockRig();
    callback();
    return 0;
}
