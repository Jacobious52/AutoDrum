#include "Amp.hpp"
#include "Jam.hpp"
#include <NAM/get_dsp.h>
#include <NAM/linear.h>
#include <NAM/slimmable.h>
#include <cstring>
#include <fstream>
#include <numbers>

namespace ad {
namespace {
constexpr int modelRate = 48000, blockSize = 256, taps = 8192;
constexpr double pi = std::numbers::pi;
float db(float value) { return std::pow(10.f, value * .05f); }

// Each converter always starts at time zero. Producing ceil(n*to/from)
// samples across arbitrary callback boundaries avoids cumulative drift.
// The 48 kHz path bypasses both converters.
class Converter {
    static constexpr int length = 40, phases = 256;
    float weights[phases][length]{}, history[length * 2]{};
    int write = 0;
    double src = 0, dst = 0, phase = 0;

  public:
    void setup(double from, double to) {
        src = from;
        dst = to;
        const double cutoff = .91 * std::min(1., to / from);
        for (int p = 0; p < phases; ++p) {
            double sum = 0;
            for (int j = 0; j < length; ++j) {
                const double x = j + 1 - length * .5 - double(p) / phases;
                const double win = .42 + .50 * std::cos(2 * pi * x / length)
                                      + .08 * std::cos(4 * pi * x / length);
                const double sinc = x == 0 ? cutoff : std::sin(pi * cutoff * x) / (pi * x);
                sum += weights[p][j] = float(sinc * win);
            }
            for (auto &w : weights[p])
                w /= sum;
        }
    }
    int push(float in, float *out) {
        history[write] = history[write + length] = in;
        write = (write + 1) % length;
        int n = 0;
        while (phase < dst) {
            const auto row = weights[std::min(phases - 1, int(phase * phases / dst))];
            float value = 0;
            for (int j = 0; j < length; ++j)
                value += row[j] * history[write + j];
            out[n++] = value;
            phase += src;
        }
        phase -= dst;
        return n;
    }
};
} // namespace

struct Amp::State {
    std::unique_ptr<nam::DSP> model;
    std::unique_ptr<nam::Linear> speaker;
    Converter toModel, fromModel;
    double rate = modelRate;
    Filter tight, bottom, presence;
    float in[blockSize]{}, driven[blockSize]{}, voiced[blockSize]{}, envelope[blockSize]{};
    float dryLevel = 0, gate = 0, drive = 1, presenceMix = 0;
    bool started = false;
    // Resample at most 64 input frames per pass. At the supported rates
    // this expands to at most 192 model frames or four surplus host frames.
    float pending[80]{};
    int extra = 0;

    void render(int count, const ADParams &p) {
        const float target = db(clamp(p.ampDrive, -18.f, 24.f));
        const float floor = db(clamp(p.ampGate, -80.f, -30.f));
        const float brightness = clamp(p.ampPresence / 9.f, -1.f, 1.f);
        if (!started) {
            drive = target;
            presenceMix = brightness;
            started = true;
        }
        for (int i = 0; i < count; ++i) {
            const float x = std::isfinite(in[i]) ? clamp(in[i], -1.f, 1.f) : 0;
            // A separate soft gate follows the unboosted input. A quiet
            // sustained note decays naturally without retriggering the kit.
            dryLevel = std::max(dryLevel * .9986f, std::abs(x));
            const float open = p.ampGate <= -80 ? 1.f : clamp(dryLevel / floor - .42f, 0.f, 1.f);
            gate += (open > gate ? .055f : .0008f) * (open - gate);
            envelope[i] = gate;
            drive += .004f * (target - drive);
            // The captured boost already drives the amp. Preserve pick dynamics.
            in[i] = clamp(drive * tight.tick(x), -1.f, 1.f);
        }
        float *input = in, *output = driven;
        model->process(&input, &output, count);
        // Gate the amp before the cabinet so the mic and room can ring out.
        for (int i = 0; i < count; ++i)
            driven[i] = envelope[i] * bottom.tick(std::isfinite(driven[i]) ? driven[i] : 0);
        float *mic = voiced;
        speaker->process(&output, &mic, count);
        for (int i = 0; i < count; ++i) {
            const float y = voiced[i];
            const float bright = presence.tick(y);
            presenceMix += .004f * (brightness - presenceMix);
            // Subtract only part of the resonant band when darkening.
            const float blend = presenceMix < 0 ? presenceMix * .32f : presenceMix;
            const float tone = y + blend * (bright - y);
            voiced[i] = clamp(tone, -.95f, .95f);
        }
    }
};

Amp::Amp() = default;
Amp::~Amp() = default;

bool Amp::prepare(const std::filesystem::path &model, const std::filesystem::path &cabs,
                  double rate, int cabinet, bool lite) {
    state.reset();
    if (!std::isfinite(rate) || rate < 16000 || rate > 192000 || cabinet < 0 || cabinet > 2)
        return false;
    try {
        auto s = std::make_unique<State>();
        std::ifstream file(cabs, std::ios::binary);
        std::vector<float> kernel(taps);
        constexpr auto bytes = taps * sizeof(float);
        if (!file.seekg(cabinet * bytes).read(reinterpret_cast<char *>(kernel.data()), bytes))
            return false;
        for (float sample : kernel)
            if (!std::isfinite(sample) || std::abs(sample) > 1)
                return false;
        // Prepare the zero-latency partitioned convolution before opening audio.
        s->speaker = std::make_unique<nam::Linear>(1, 1, taps, false, kernel, modelRate);
        s->speaker->Reset(modelRate, blockSize);
        s->model = nam::get_dsp(model, {.prewarm = false});
        if (!s->model || s->model->GetExpectedSampleRate() != modelRate ||
            s->model->NumInputChannels() != 1 || s->model->NumOutputChannels() != 1)
            return false;
        if (lite)
            if (auto *sized = dynamic_cast<nam::SlimmableModel *>(s->model.get()))
                sized->SetSlimmableSize(0);
        s->model->SetPrewarmOnReset(true);
        s->model->Reset(modelRate, blockSize);
        s->rate = rate;
        if (rate != modelRate) {
            s->toModel.setup(rate, modelRate);
            s->fromModel.setup(modelRate, rate);
        }
        s->tight.setup(1, 40, .71, 0, modelRate);
        s->bottom.setup(1, 65, .71, 0, modelRate);
        s->presence.setup(2, 2750, .88, 9, modelRate);
        state = std::move(s);
    } catch (const std::exception &) {
        return false;
    }
    return true;
}

void Amp::process(const float *input, float *output, int frames, const ADParams &p) {
    if (!state) {
        std::fill_n(output, frames, 0.f);
        return;
    }
    auto &s = *state;
    while (frames > 0) {
        const bool native = s.rate == modelRate;
        const int n = std::min(frames, native ? blockSize : 64);
        if (native) {
            std::copy_n(input, n, s.in);
            s.render(n, p);
            std::copy_n(s.voiced, n, output);
        } else {
            int count = 0;
            for (int j = 0; j < n; ++j)
                count += s.toModel.push(std::isfinite(input[j]) ? input[j] : 0, s.in + count);
            if (count)
                s.render(count, p);
            for (int j = 0; j < count; ++j)
                s.extra += s.fromModel.push(s.voiced[j], s.pending + s.extra);
            int ready = std::min(n, s.extra);
            std::copy_n(s.pending, ready, output);
            std::fill(output + ready, output + n, 0.f);
            s.extra -= ready;
            std::memmove(s.pending, s.pending + ready, s.extra * sizeof(float));
        }
        input += n;
        output += n;
        frames -= n;
    }
}
} // namespace ad
