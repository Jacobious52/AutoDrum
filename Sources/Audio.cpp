#include "Take.hpp"
#include "Clip.hpp"
#include "Amp.hpp"
#include "Routing.hpp"
#include <CoreAudio/CoreAudio.h>
#include <CoreAudio/HostTime.h>
#include <CoreMIDI/CoreMIDI.h>
#include <AudioToolbox/AudioToolbox.h>
#include <cstring>
#include <memory>

using namespace ad;
namespace {
constexpr auto input = kAudioObjectPropertyScopeInput, output = kAudioObjectPropertyScopeOutput;
constexpr auto global = kAudioObjectPropertyScopeGlobal;
constexpr auto auIn = kAudioUnitScope_Input, auOut = kAudioUnitScope_Output,
               auGlobal = kAudioUnitScope_Global;
constexpr UInt32 maximum = 8192;

template <class T>
T value(AudioObjectID id, AudioObjectPropertySelector sel, AudioObjectPropertyScope scope = global) {
    AudioObjectPropertyAddress a{sel, scope, kAudioObjectPropertyElementMain};
    T x{};
    UInt32 size = sizeof(T);
    if (AudioObjectGetPropertyData(id, &a, 0, nullptr, &size, &x) != noErr)
        return {};
    return x;
}
void name(AudioObjectID id, AudioObjectPropertySelector sel, char *dest) {
    auto s = value<CFStringRef>(id, sel);
    if (!s)
        return;
    CFStringGetCString(s, dest, 512, kCFStringEncodingUTF8);
    CFRelease(s);
}
UInt32 channels(AudioObjectID id, AudioObjectPropertyScope scope) {
    AudioObjectPropertyAddress a{kAudioDevicePropertyStreamConfiguration, scope, 0};
    UInt32 size = 0, total = 0;
    if (AudioObjectGetPropertyDataSize(id, &a, 0, nullptr, &size) || size < sizeof(UInt32))
        return 0;
    std::vector<uint8_t> mem(size);
    auto *list = reinterpret_cast<AudioBufferList *>(mem.data());
    if (!AudioObjectGetPropertyData(id, &a, 0, nullptr, &size, list))
        for (UInt32 i = 0; i < list->mNumberBuffers; ++i)
            total += list->mBuffers[i].mNumberChannels;
    return total;
}
struct BufferChange {
    UInt32 device = 0, original = 0, applied = 0;
    void set(UInt32 id, UInt32 frames) {
        AudioObjectPropertyAddress a{kAudioDevicePropertyBufferFrameSize, global, 0};
        original = value<UInt32>(id, a.mSelector);
        if (!original || !frames || original == frames)
            return;
        if (!AudioObjectSetPropertyData(id, &a, 0, nullptr, sizeof frames, &frames)) {
            device = id;
            applied = value<UInt32>(id, a.mSelector);
        }
    }
    void restore() {
        AudioObjectPropertyAddress a{kAudioDevicePropertyBufferFrameSize, global, 0};
        if (device && value<UInt32>(device, a.mSelector) == applied)
            AudioObjectSetPropertyData(device, &a, 0, nullptr, sizeof original, &original);
        device = 0;
    }
};
struct MIDI {
    MIDIClientRef client = 0;
    MIDIEndpointRef endpoint = 0;
    std::atomic<bool> on{false};
    std::thread worker;
    Queue<Hit, 1024> queue;
    bool enable(bool enabled) {
        if (enabled == on)
            return true;
        if (!enabled) {
            on = false;
            if (worker.joinable())
                worker.join();
            return true;
        }
        if (!client && MIDIClientCreate(CFSTR("AutoDrum"), nullptr, nullptr, &client))
            return false;
        if (!endpoint &&
            MIDISourceCreateWithProtocol(client, CFSTR("AutoDrum Drums"), kMIDIProtocol_1_0, &endpoint))
            return false;
        on = true;
        worker = std::thread([this] {
            using namespace std::chrono;
            std::array<steady_clock::time_point, Count> offs{};
            while (on) {
                Hit h;
                auto now = steady_clock::now();
                while (queue.pop(h)) {
                    send(h.drum, h.velocity);
                    offs[h.drum] = now + milliseconds(20);
                }
                for (int i = 0; i < Count; ++i)
                    if (offs[i].time_since_epoch().count() && now >= offs[i]) {
                        send(i, 0);
                        offs[i] = {};
                    }
                std::this_thread::sleep_for(microseconds(600));
            }
            for (int i = 0; i < Count; i++)
                if (offs[i].time_since_epoch().count())
                    send(i, 0);
        });
        return true;
    }
    void send(int d, uint8_t vel) {
        MIDIEventList list{};
        auto *packet = MIDIEventListInit(&list, kMIDIProtocol_1_0);
        UInt32 word = (vel ? 0x20990000u : 0x20890000u) | (notes[d] << 8) | vel;
        MIDIEventListAdd(&list, sizeof list, packet, 0, 1, &word);
        MIDIReceivedEventList(endpoint, &list);
    }
    ~MIDI() {
        enable(false);
        if (client)
            MIDIClientDispose(client);
    }
};
struct Audio final : Observer {
    AudioUnit out = nullptr, in = nullptr;
    BufferChange changeIn, changeOut;
    bool split = false, live = false, mono = false;
    Channels route;
    std::filesystem::path resources;
    Amp amp;
    bool lite = false;
    int cabinet = 0, ampTail = 0;
    std::array<float, maximum> modeled{};
    double sr = 0, hostTicksPerFrame = 0;
    std::array<float, maximum> raw{}, tempR{}, wetL{}, wetR{};
    std::array<Stereo, maximum> processed{};
    Kit kit;
    Jam jam;
    Pipe pipe;
    Take take;
    ClipTap clip;
    MIDI midi;
    Queue<int, 128> pads;
    Queue<ADParams, 512> params;
    ADParams setting = defaults, current = defaults;
    Queue<ADStats, 2048> stats;
    ADStats last{};
    uint32_t ticks = 0;
    std::atomic<uint32_t> errors{0};
    std::string error;
    bool fail(const char *reason, OSStatus code = 0) {
        error = reason;
        if (code)
            error += " (" + std::to_string(code) + ")";
        return false;
    }
    void note(Hit h) override {
        take.note(h);
        if (midi.on.load(std::memory_order_relaxed))
            midi.queue.push(h);
    }
    void apply(ADParams p) {
        // Auditioning one pad or previewing the kit must never start a click.
        if (!live)
            p.metronome = 0;
        current = p;
        jam.set(p);
    }
    void process(UInt32 n, float *l, float *r) {
        const bool filming = clip.begin();
        // The newest input sample has arrived. The output callback's HAL
        // timestamp refers to a future playback deadline on duplex devices.
        const auto hostEnd = filming ? AudioGetCurrentHostTime() : 0;
        ADParams next;
        while (params.pop(next))
            apply(next);
        take.begin(jam.clock());
        int pad;
        while (pads.pop(pad)) {
            if (pad == -2)
                jam.cueFill();
            else if (pad == -1)
                jam.rearm();
            else
                jam.strike(pad);
        }
        ADStats s{};
        const int guitar = filming ? clip.source() : current.clipGuitar;
        const bool needsAmp = live && (current.monitor == 2 || guitar == 2);
        if (needsAmp)
            ampTail = int(sr * .40);
        // Finish the monitor fade and clear the model history, then stop
        // spending CPU on the amp when using direct hardware monitoring.
        const bool activeAmp = live && ampTail > 0;
        if (activeAmp) {
            if (needsAmp)
                amp.process(raw.data(), modeled.data(), n, current);
            else {
                std::fill_n(modeled.data(), n, 0.f);
                amp.process(modeled.data(), modeled.data(), n, current);
                ampTail -= int(n);
            }
        }
        for (UInt32 i = 0; i < n; ++i) {
            float x = live && std::isfinite(raw[i]) ? clamp(raw[i], -1.f, 1.f) : 0;
            float dl, dr;
            Stereo z;
            const bool fx = live && route.fxFirst >= 0;
            const float wl = fx && std::isfinite(wetL[i]) ? wetL[i] : 0;
            const float wr = route.fxStereo ? (fx && std::isfinite(wetR[i]) ? wetR[i] : 0) : wl;
            const float tone = activeAmp ? modeled[i] : 0;
            jam.render(x, z.l, z.r, dl, dr, wl, wr, tone);
            take.frame({x, dl, dr});
            const float gl = guitar == 3 ? wl : guitar == 2 ? tone : x;
            const float gr = guitar == 3 ? wr : gl;
            if (filming && clip.append(gl, gr, dl, dr))
                clip.flush(hostEnd - uint64_t((n - i - 1) * hostTicksPerFrame), jam.view, current);
            s.wet = std::max({s.wet, std::abs(gl), std::abs(gr)});
            s.drums = std::max({s.drums, std::abs(dl), std::abs(dr)});
            s.input = std::max(s.input, std::abs(x));
            s.output = std::max(s.output, std::max(std::abs(z.l), std::abs(z.r)));
            if (split)
                processed[i] = z;
            else {
                l[i] = z.l;
                r[i] = z.r;
            }
        }
        take.end();
        if (filming) {
            clip.flush(hostEnd, jam.view, current);
            clip.end();
        }
        if (split && !pipe.send(processed.data(), n))
            ++errors;
        auto &v = jam.view;
        s.tempo = v.bpm;
        s.progress = v.progress;
        s.beat = v.beat;
        s.bar = v.bar;
        s.status = v.phase;
        s.style = v.style;
        s.fillQueued = v.fillQueued;
        s.section = v.section;
        s.sectionBars = v.sectionBars;
        s.sectionQueued = v.sectionQueued;
        s.learned = v.learned;
        s.feel = v.feel;
        s.styleReason = v.styleReason;
        s.nextStyle = v.nextStyle;
        s.lead = v.lead;
        s.picks = v.picks;
        s.frames = n;
        s.callbacks = ++ticks;
        s.rate = sr;
        std::copy_n(v.hits, Count, s.hits);
        stats.push(s);
    }
    bool read(AudioUnitRenderActionFlags *flags, const AudioTimeStamp *ts, UInt32 n) {
        struct Planes {
            UInt32 count;
            AudioBuffer planes[3];
        } list{UInt32(route.count()),
               {{1, n * 4, raw.data()}, {1, n * 4, wetL.data()}, {1, n * 4, wetR.data()}}};
        static_assert(offsetof(Planes, planes) == offsetof(AudioBufferList, mBuffers));
        if (AudioUnitRender(split ? in : out, flags, ts, 1, n,
                            reinterpret_cast<AudioBufferList *>(&list))) {
            ++errors;
            std::fill_n(raw.data(), n, 0.f);
            if (route.fxFirst >= 0) {
                std::fill_n(wetL.data(), n, 0.f);
                std::fill_n(wetR.data(), n, 0.f);
            }
            return false;
        }
        return true;
    }
    static OSStatus capture(void *ctx, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *ts,
                            UInt32, UInt32 n, AudioBufferList *) {
        auto &a = *static_cast<Audio *>(ctx);
        if (!n || n > maximum)
            return kAudioUnitErr_TooManyFramesToProcess;
        a.read(flags, ts, n);
        a.process(n, nullptr, nullptr);
        return noErr;
    }
    static OSStatus render(void *ctx, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *ts,
                           UInt32, UInt32 n, AudioBufferList *io) {
        auto &a = *static_cast<Audio *>(ctx);
        if (!io || !n || n > maximum || io->mNumberBuffers < (a.mono ? 1u : 2u))
            return kAudio_ParamError;
        auto *l = static_cast<float *>(io->mBuffers[0].mData);
        auto *r = a.mono ? a.tempR.data() : static_cast<float *>(io->mBuffers[1].mData);
        if (!l || !r)
            return kAudio_ParamError;
        if (a.split) {
            if (!a.pipe.receive(l, r, n))
                ++a.errors;
        } else {
            if (a.live)
                a.read(flags, ts, n);
            a.process(n, l, r);
        }
        if (a.mono)
            for (UInt32 i = 0; i < n; i++)
                l[i] = (l[i] + r[i]) * .5f;
        return noErr;
    }
    bool configure(AudioUnit &u, UInt32 id, bool record, bool playback, int channel, int pair) {
        AudioComponentDescription desc{kAudioUnitType_Output, kAudioUnitSubType_HALOutput,
                                       kAudioUnitManufacturer_Apple, 0, 0};
        auto component = AudioComponentFindNext(nullptr, &desc);
        OSStatus err = 0;
        if (!component || (err = AudioComponentInstanceNew(component, &u)))
            return fail("Core Audio is unavailable", err);
        auto prop = [&](auto key, auto scope, UInt32 bus, const auto &x) {
            return (err = AudioUnitSetProperty(u, key, scope, bus, &x, sizeof x)) == noErr;
        };
        if (!prop(kAudioOutputUnitProperty_EnableIO, auIn, 1, UInt32(record)) ||
            !prop(kAudioOutputUnitProperty_EnableIO, auOut, 0, UInt32(playback)) ||
            !prop(kAudioOutputUnitProperty_CurrentDevice, auGlobal, 0, id))
            return fail("Could not open the selected audio device", err);
        double rate = value<Float64>(id, kAudioDevicePropertyNominalSampleRate);
        AudioStreamBasicDescription fmt{rate,
                                        kAudioFormatLinearPCM,
                                        UInt32(kAudioFormatFlagsNativeFloatPacked) |
                                            kAudioFormatFlagIsNonInterleaved,
                                        4,
                                        1,
                                        4,
                                        1,
                                        32,
                                        0};
        if (record) {
            const auto map = route.map(channel);
            fmt.mChannelsPerFrame = route.count();
            if (!prop(kAudioUnitProperty_StreamFormat, auOut, 1, fmt) ||
                (err = AudioUnitSetProperty(u, kAudioOutputUnitProperty_ChannelMap, auOut, 1,
                                            map.data(), fmt.mChannelsPerFrame * sizeof(SInt32))))
                return fail(route.fxFirst < 0 ? "Could not route the selected guitar channel."
                                               : "Could not open the FX return. Check Audio settings.", err);
        }
        if (playback) {
            auto count = channels(id, output);
            auto map = route.speakers(pair, int(count));
            if (map.empty())
                return fail("Select a connected audio output channel.");
            mono = count == 1 || route.monoOutput;
            fmt.mChannelsPerFrame = mono ? 1 : 2;
            if (!prop(kAudioUnitProperty_StreamFormat, auIn, 0, fmt))
                return fail("Unsupported output format", err);
            if (count > fmt.mChannelsPerFrame &&
                (err = AudioUnitSetProperty(u, kAudioOutputUnitProperty_ChannelMap, auIn, 0,
                                            map.data(), count * sizeof(SInt32))))
                return fail("Could not route the selected output channels", err);
        }
        AURenderCallbackStruct cb{playback ? render : capture, this};
        if (!prop(playback ? UInt32(kAudioUnitProperty_SetRenderCallback)
                           : UInt32(kAudioOutputUnitProperty_SetInputCallback),
                  playback ? auIn : auGlobal, 0, cb))
            return fail("Could not attach the audio callback", err);
        if ((err = AudioUnitInitialize(u)))
            return fail("Core Audio initialization failed", err);
        return true;
    }
    bool start(int mode, UInt32 source, int channel, UInt32 dest, int pair, int frames) {
        stop();
        error.clear();
        live = mode == 2;
        split = live && source != dest;
        ampTail = 0;
        if (live && !route.valid(channel, int(channels(source, input))))
            return fail("Check the guitar input and FX return channels in Audio settings.");
        if (live && route.fxFirst < 0 && (setting.monitor == 3 || setting.clipGuitar == 3))
            return fail("Choose an FX return or switch to the guitar input in Audio settings.");
        auto outRate = value<Float64>(dest, kAudioDevicePropertyNominalSampleRate);
        sr = live ? value<Float64>(source, kAudioDevicePropertyNominalSampleRate) : outRate;
        if (!std::isfinite(sr) || !std::isfinite(outRate) || sr < 16000 || sr > 192000 || outRate < 16000 || outRate > 192000)
            return fail("Use an audio device at 44.1 or 48 kHz");
        if (live && !amp.prepare(resources / "5153.nam", resources / "Cabinets.fir", sr, cabinet, lite))
            return fail("Cannot prepare the bundled NAM amp. Reinstall the complete AutoDrum app.");
        hostTicksPerFrame = AudioGetHostClockFrequency() / sr;
        if (live && frames > 0) {
            changeIn.set(source, frames);
            if (split)
                changeOut.set(dest, frames);
        }
        if (split && !configure(in, source, true, false, channel, 0))
            return false;
        if (!configure(out, dest, live && !split, true, channel, pair))
            return false;
        if (split)
            pipe.reset(sr, outRate,
                       std::max(16u, value<UInt32>(source, kAudioDevicePropertyBufferFrameSize)));
        stats.reset();
        pads.reset();
        params.reset();
        last = {};
        last.beat = -1;
        errors = 0;
        ticks = 0;
        jam.reset(sr, &kit, this, mode == 1);
        apply(setting);
        OSStatus err;
        if (split && (err = AudioOutputUnitStart(in)))
            return fail("Could not start guitar input. Check microphone access", err);
        if ((err = AudioOutputUnitStart(out)))
            return fail("Could not start audio. Check the selected devices", err);
        return true;
    }
    void stop() {
        clip.stop();
        for (auto u : {in, out})
            if (u) {
                AudioOutputUnitStop(u);
                AudioUnitUninitialize(u);
                AudioComponentInstanceDispose(u);
            }
        in = out = nullptr;
        take.stop();
        changeOut.restore();
        changeIn.restore();
    }
    ~Audio() { stop(); }
};
Audio &audio(ADHandle h) { return *static_cast<Audio *>(h); }
} // namespace

int adDevices(ADDevice *list, int max, uint32_t *defaultOutput) {
    *defaultOutput = value<UInt32>(kAudioObjectSystemObject, kAudioHardwarePropertyDefaultOutputDevice);
    AudioObjectPropertyAddress a{kAudioHardwarePropertyDevices, global, 0};
    UInt32 bytes = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &a, 0, nullptr, &bytes))
        return 0;
    std::vector<UInt32> devices(bytes / sizeof(UInt32));
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, &bytes, devices.data()))
        return 0;
    int n = 0;
    for (UInt32 id : devices) {
        if (n >= max)
            break;
        if (!value<UInt32>(id, kAudioDevicePropertyDeviceIsAlive))
            continue;
        ADDevice d{};
        d.id = id;
        d.inputs = channels(id, input);
        d.outputs = channels(id, output);
        d.transport = value<UInt32>(id, kAudioDevicePropertyTransportType);
        d.rate = value<Float64>(id, kAudioDevicePropertyNominalSampleRate);
        d.frames = value<UInt32>(id, kAudioDevicePropertyBufferFrameSize);
        name(id, kAudioObjectPropertyName, d.name);
        name(id, kAudioDevicePropertyDeviceUID, d.uid);
        if (d.uid[0] && (d.inputs || d.outputs))
            list[n++] = d;
    }
    return n;
}
int adChannelName(uint32_t device, int isInput, int channel, char *text, uint32_t size) {
    if (!text || !size || channel < 1)
        return 0;
    AudioObjectPropertyAddress address{kAudioObjectPropertyElementName,
                                       isInput ? input : output, UInt32(channel)};
    CFStringRef s = nullptr;
    UInt32 bytes = sizeof(s);
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &bytes, &s) || !s)
        return 0;
    const bool ok = CFStringGetCString(s, text, size, kCFStringEncodingUTF8);
    CFRelease(s);
    return ok && text[0];
}
ADHandle adCreate(const char *file) {
    auto engine = std::make_unique<Audio>();
    if (!engine->kit.load(file))
        return nullptr;
    engine->resources = std::filesystem::path(file).parent_path();
    return engine.release();
}
void adDestroy(ADHandle h) { delete static_cast<Audio *>(h); }
void adSet(ADHandle h, ADParams p) {
    auto &a = audio(h);
    a.setting = p;
    if (a.out)
        a.params.push(p);
}
void adRoute(ADHandle h, int first, int stereo, int mono, int cabinet, int lite) {
    auto &a = audio(h);
    if (a.out || a.in)
        return;
    a.route = {first, bool(stereo), bool(mono)};
    a.cabinet = cabinet;
    a.lite = lite;
}
void adStrike(ADHandle h, int drum) { audio(h).pads.push(drum); }
void adRearm(ADHandle h) { audio(h).pads.push(-1); }
void adFill(ADHandle h) { audio(h).pads.push(-2); }
int adStart(ADHandle h, int mode, uint32_t src, int ch, uint32_t dst, int pair, int frames) {
    auto &a = audio(h);
    if (a.start(mode, src, ch, dst, pair, frames))
        return 1;
    a.stop();
    return 0;
}
void adStop(ADHandle h) { audio(h).stop(); }
ADStats adStats(ADHandle h) {
    auto &a = audio(h);
    auto &s = a.last;
    s.input = s.output = s.wet = s.drums = 0;
    ADStats next;
    while (a.stats.pop(next)) {
        next.input = std::max(s.input, next.input);
        next.output = std::max(s.output, next.output);
        next.wet = std::max(s.wet, next.wet);
        next.drums = std::max(s.drums, next.drums);
        s = next;
    }
    s.errors = a.errors;
    s.dropped = a.take.lost;
    s.takeSeconds = a.sr > 0 ? a.take.length.load() / a.sr : 0;
    return s;
}
const char *adError(ADHandle h) { return audio(h).error.c_str(); }
int adRecord(ADHandle h, const char *path) {
    auto &a = audio(h);
    if (!a.out || !a.live || a.clip.active())
        return 0;
    float reference = a.setting.bpm * (a.setting.tempoMode == HalfTime ? .5f : 1.f);
    return a.take.start(path, int(a.sr), a.last.tempo > 0 ? a.last.tempo : reference);
}
int adEndRecord(ADHandle h) { return audio(h).take.stop(); }
int adClipReady(ADHandle h) {
    auto &a = audio(h);
    return a.out && a.live && !a.take.enabled ? int(a.sr) : 0;
}
int adClipBegin(ADHandle h, float wetGain, float drumGain) {
    auto &a = audio(h);
    int rate = adClipReady(h);
    if (!rate || a.clip.active())
        return 0;
    a.clip.start(wetGain, drumGain, a.setting.clipGuitar);
    return rate;
}
void adClipEnd(ADHandle h) { audio(h).clip.stop(); }
int adClipRead(ADHandle h, ADClipBlock *block) { return audio(h).clip.read(*block); }
uint32_t adClipLost(ADHandle h) { return audio(h).clip.lost; }
int adMidi(ADHandle h, int enabled) { return audio(h).midi.enable(enabled != 0); }
