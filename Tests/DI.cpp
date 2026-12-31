// Offline entry point for Tools/check_di.py. The detector, clock, drum
// samples and mixer are the ones used during a live jam. No audio devices.
#include "Jam.hpp"
#include "Amp.hpp"
using namespace ad;

namespace {
struct Trace final : Observer {
    int *events;
    int count = 0, capacity;
    Trace(int *out, int size) : events(out), capacity(size) {}
    void push(int frame, int instrument, int value) {
        if (count < capacity) {
            events[3 * count] = frame;
            events[3 * count + 1] = instrument;
            events[3 * count + 2] = value;
        }
        ++count;
    }
    void note(Hit h) override { push(int(h.frame), h.drum, h.velocity); }
};
}

// Trace conventions: -1 pick, -2 tempo in thousandths of a BPM, -3 phase,
// -4 Smart starts (1) or leaves (0) lead accompaniment.
// Optional output is left/right monitor followed by the isolated drum stem.
extern "C" int replayDIWithIntensity(const float *audio, int frames, int rate, const float *settings,
                                     int *events, int capacity, float *output, float *stats,
                                     float intensity) {
    static Kit kit;
    static const bool loaded = kit.load("Resources/Forge.adk");
    if (!loaded || rate < 16000 || rate > 192000 || frames <= 0)
        return -1;
    auto p = defaults;
    p.tempoMode = int(settings[0]);
    p.bpm = settings[1];
    p.pedal = int(settings[2]);
    p.style = int(settings[3]);
    p.threshold = settings[4];
    p.lockTempo = int(settings[5]);
    p.drums = settings[6];
    p.punch = settings[7];
    p.fills = settings[8];
    p.humanize = settings[9];
    p.energy = intensity;
    p.monitor = output ? 2 : 0;
    p.guitar = .90f;
    Amp amp;
    std::vector<float> modeled;
    if (output) {
        if (!amp.prepare("Resources/5153.nam", "Resources/Cabinets.fir", rate, 0, false))
            return -5;
        modeled.resize(frames);
        amp.process(audio, modeled.data(), frames, p);
    }
    Trace trace(events, capacity);
    Jam jam;
    jam.reset(rate, &kit, &trace);
    jam.set(p);
    float peak = 0;
    double power = 0;
    for (int i = 0; i < frames; ++i) {
        const auto before = jam.view.picks;
        const float bpm = jam.view.bpm;
        const int phase = jam.view.phase;
        const bool lead = jam.view.lead;
        float l, r, dl, dr;
        if (!std::isfinite(audio[i]))
            return -2;
        jam.render(clamp(audio[i], -1.f, 1.f), l, r, dl, dr, 0, 0, output ? modeled[i] : 0);
        if (!std::isfinite(l + r + dl + dr) || std::max(std::abs(l), std::abs(r)) > .941f)
            return -3;
        if (before != jam.view.picks)
            trace.push(i, -1, 0);
        if (bpm != jam.view.bpm)
            trace.push(i, -2, int(std::lround(jam.view.bpm * 1000)));
        if (phase != jam.view.phase)
            trace.push(i, -3, jam.view.phase);
        if (lead != jam.view.lead)
            trace.push(i, -4, jam.view.lead);
        if (output) {
            *output++ = l;
            *output++ = r;
            *output++ = dl;
            *output++ = dr;
        }
        peak = std::max({peak, std::abs(dl), std::abs(dr)});
        power += dl * dl + dr * dr;
    }
    stats[0] = peak;
    stats[1] = float(std::sqrt(power / (2. * frames)));
    return trace.count <= capacity ? trace.count : -4;
}

// Preserve the original entry point for existing ten-parameter replay tools.
extern "C" int replayDI(const float *audio, int frames, int rate, const float *settings,
                        int *events, int capacity, float *output, float *stats) {
    return replayDIWithIntensity(audio, frames, rate, settings, events, capacity, output, stats,
                                 defaults.energy);
}

// Capture every beat so a change halfway through the last bar cannot hide
// in the downbeat report. Only the reference tempo is supplied to Jam.
extern "C" int replaySectionBeats(const float *audio, int frames, int rate, float bpm, int *beats, int capacity) {
    auto p = defaults;
    p.tempoMode = FixedTempo;
    p.metronome = p.monitor = 0;
    p.sectionMode = 1;
    p.style = Rock;
    p.chorusStyle = British;
    p.bpm = bpm;
    Jam jam;
    jam.reset(rate, nullptr, nullptr);
    jam.set(p);
    int n = 0;
    for (int i = 0; i < frames; ++i) {
        const auto before = jam.view.beat;
        float l, r, dl, dr;
        jam.render(audio[i], l, r, dl, dr);
        if (jam.view.beat == before) continue;
        if (n >= capacity || jam.view.beat != n % 4 || jam.view.bar != n / 4 + 1 ||
            jam.view.style != (jam.view.section == 2 ? British : Rock) ||
            (n % 2 && beats[n-1] != jam.view.section))
            return -1;
        beats[n++] = jam.view.section;
    }
    return n;
}

// Emit one record for the opening and every subsequent style change.
// This deliberately gets no information about the contents of the riff.
extern "C" int replayStyles(const float *audio, int frames, int rate, float hint, int fixed,
                            int range, int pedal, int click, int *out, int capacity) {
    auto p = defaults;
    p.monitor = 0;
    p.tempoMode = fixed ? FixedTempo : AutoTempo;
    p.bpm = hint;
    p.metronome = click;
    p.autoStyle = range;
    p.pedal = pedal;
    Jam jam;
    jam.reset(rate, nullptr, nullptr);
    jam.set(p);
    int n = 0;
    double origin = 0, tempo = 0;
    for (int i = 0; i < frames; ++i) {
        int before = jam.view.style, bar = jam.view.bar;
        float l, r, dl, dr;
        jam.render(audio[i], l, r, dl, dr);
        const auto &v = jam.view;
        if (!v.bpm) continue;
        if (!tempo) {
            tempo = v.bpm;
            origin = i - (v.bar - 1 + double(v.progress)) * rate * 240 / tempo;
        }
        if (v.bpm != tempo || !AutoStyle::allowed(v.style, range) || v.section)
            return -1;
        if (v.phase == CountingIn || (n && v.style == before)) continue;
        if (n >= capacity || (n && (v.bar == bar || v.beat != 0))) return -2;
        if (n && std::abs(i - origin - (v.bar - 1) * rate * 240 / tempo) > 2)
            return -3;
        out[4*n] = i;
        out[4*n+1] = v.style;
        out[4*n+2] = int(std::lround(tempo*1000));
        out[4*n+3] = v.styleReason;
        ++n;
    }
    return n;
}
