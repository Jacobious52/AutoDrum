#pragma once
#include "Bridge.h"
#include "Feel.hpp"
#include "Opening.hpp"
#include "Sections.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <vector>

namespace ad {
using std::clamp;
enum Drum { Kick, Snare, Hat, Open, Ride, Crash, China, High, Mid, Floor, Bell, Count };
enum Style {
    Metalcore = ADStyleMetalcore, Breakdown = ADStyleBreakdown, Thrash = ADStyleThrash,
    Blast = ADStyleBlast, Groove = ADStyleGroove, Chugs = ADStyleChugs,
    British = ADStyleBritish, Gallop = ADStyleGallop, ReverseGallop = ADStyleReverse,
    Rock = ADStyleRock, HardRock = ADStyleHardRock, Punk = ADStylePunk,
    NewWave = ADStyleNewWave, Funk = ADStyleFunk, Shuffle = ADStyleShuffle, Reggae = ADStyleReggae,
    StyleCount = ADStyleCount
};
enum Phase { Waiting, Learning, Tracking, Fixed, Following, Locked, CountingIn };
enum TempoMode { AutoTempo, FixedTempo, HalfTime };
enum Pedal { Follow, Smart, Sixteenths, Band };
constexpr uint8_t notes[] = {36, 38, 42, 46, 51, 49, 52, 50, 47, 43, 53};
constexpr ADParams defaults{0, Smart, AutoTempo, 2, 140, -40, .66, .44, .22,
                            .54, .70, 1, 1, 1, 1, .6, 1, 1, .6, 1, 3, -57, 0, 0, -1};
struct Sample {
    std::vector<float> data, punchDelta;
    int length = 0;
};
struct Kit {
    Sample sounds[Count][2][4];
    bool load(const char *file);
};
struct Peak {
    float level = 0, treble = 0;
};

// Power in the first two and three FFT bins, and across the whole signal.
// A pitched lead usually loses the low string's energy even when played
// at the same level and subdivision as the preceding riff.
struct Tone {
    float bass = 0, low = 0, power = 0;
    int peak = 0;
};

// Compare the energy in individual partials with their recent peaks to
// distinguish a new chord from volume fluctuations within a held note.
class Spectrum {
    static constexpr int n = 128, bins = n / 2;
    using Complex = std::complex<float>;
    // Retain another FFT window for measuring low-string periodicity.
    std::array<float, n * 2> history{};
    std::array<float, n> window{};
    std::array<Complex, bins> roots{};
    std::array<unsigned, n> reverse{};
    std::array<std::array<float, bins>, 5> peaks{};
    int ratio = 8, count = 0, head = 0, hop = 0, cycle = 0;
    float sum = 0;
    bool changed(float gate, bool sustained);

  public:
    Tone tone;
    void reset(double sr);
    float pitch(double sr) const;
    bool periodicLow(double sr, float confidence) const;
    bool updated() const { return hop == 0 && count == 0; }
    bool tick(float x, float gate, bool sustained) {
        sum += x;
        if (++count < ratio)
            return false;
        history[head] = sum / ratio;
        head = (head + 1) % (2 * n);
        count = 0;
        sum = 0;
        if (++hop < 12)
            return false;
        hop = 0;
        return changed(gate, sustained);
    }
};

// Peaks over short windows rather than individual sample differences avoid
// treating the positive and negative halves of a vibrating string as picks.
class Detector {
    Spectrum spectrum;
    Peak held, older, previous, bucket;
    int life = 0;
    int spectral = 0, valley = 0;
    float prev2 = 0, prev = 0, edge = 0, bite = 0;
    float hp = 0, body = 0, dc = 0, low = 0;
    Peak peak, env, bed;
    float rate = 0, decay = 0, avg = 0, recent = 0;
    int hop = 0, count = 0, age = 0, candidate = 0;
    float priorPeak = 0, before = 0, onsetHigh = 0, onsetEdge = 0, detail = 0, noise = 0;

  public:
    void reset(double sr);
    float tick(float x, float gate);
    float level() const { return recent; }
    Tone tone() const { return spectrum.tone; }
    bool newTone() const { return spectrum.updated(); }
    float pitch() const { return spectrum.pitch(rate); }
    bool periodicLow(float confidence) const { return spectrum.periodicLow(rate, confidence); }
};

// Decisions for Smart only. Inspect a note after its attack, without
// introducing any delay into the normal path from pick to kick.
class GuitarPhrase {
    struct Energy {
        float sum = 0;
        unsigned frames = 0;
        void add(float power) { sum += power; ++frames; }
        float mean() const { return sum / std::max(frames, 1u); }
    };
    std::array<Energy, 4> envelope{};
    std::array<float, 88> recent{};
    size_t cursor = 0;
    bool continuous(float threshold) const;
    float recentMean(size_t back, size_t length) const;
    bool lowAccent(Tone tone, float gate);
    int accentHold = 0;
    int observation = 0, melody = 0, lowNotes = 0, muted = 0, lastPeak = 0;
    float peakPower = 0, lastPitch = 0, riffPower = 0;
    Tone body;
    bool answered = false, lowLead = false, pitched = false, spaced = false;
    bool quick = false;
    int clearFrames = 0, bassFrames = 0, trebleFrames = 0;

  public:
    bool lead = false;
    bool ringingLow = false;
    int64_t due = -1;
    float velocity = 0;
    void attack(int64_t frame, double sr, double interval, float force);
    void measure(Tone tone, double age);
    bool bassAttack(Tone tone, float gate);
    bool inspect(const Detector &detector, float gate, int64_t onset, double sr);
};

struct Tracker {
    static constexpr int capacity = 28;
    double at[capacity]{};
    int count = 0;
    void remember(double sec);
    struct Pulse { double tempo = 0, origin = 0; int division = 1; bool loose = false; };
    Pulse acquire(double hint, const Opening *opening = nullptr, bool halfTime = false) const;
    // Project the next clock update in sixteenth notes, retaining the
    // existing beat numbering even through a run of shorter notes.
    struct Correction { double tempo, phase; };
    struct Mark { double time, step; };
    std::array<Mark, 10> marks{};
    int size = 0;
    Correction follow(double position, double tempo, double scale, bool loose);
};

// A short, accented count-in heard only on the monitor output.
struct Click {
    double rate = 0;
    int frame = 0, length = 0;
    float gain = 0;
    bool accent = false;
    void start(double sr, bool downbeat);
    void release();
    float tick();
};

struct Filter {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void setup(int kind, double hz, double q, double gain, double sr);
    float tick(float x) {
        float y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

struct Hit {
    int64_t frame;
    uint8_t drum, velocity;
};
struct Observer {
    virtual void note(Hit h) = 0;

  protected:
    ~Observer() = default;
};
class Jam {
    struct Voice {
        const Sample *s = nullptr;
        int drum = 0;
        float gain = 0, tail = 1;
        double pos = 0, step = 0;
    };
    struct Pending {
        int64_t due = -1;
        int drum = 0;
        float velocity = 0;
    };
    std::array<Voice, 64> voices{};
    std::array<Pending, 16> pending{};
    unsigned rotation[Count][2]{};
    uint32_t randomState = 122333;
    float random();
    Detector detector;
    GuitarPhrase phrase;
    Tracker tracker;
    Opening opening;
    int64_t lastHand = -1;
    Click click;
    const Kit *kit = nullptr;
    Observer *observer = nullptr;
    double sr = 48000, next = 0, period = 0, bpm = 0;
    int64_t now = 0, lastPick = -1000000, lastKick = -1000000, lastSignal = 0;
    int step = 0, firstBar = 0, verseStyle = Metalcore;
    Feel feel;
    int lastLift = -16;
    bool openingAccent = false;
    bool responding() const {
        return !preview && p.pedal == Smart && (!phrase.lead || view.feel == ADFeelSpace);
    }
    int followDivision = 1;
    bool loose = false;
    Sections sections;
    // A triplet pulse can fall between the clock's straight sixteenths.
    int triplet = -1;
    bool running = false, preview = false, fillBar = false;
    bool backingKick = false, lift = false, manualFill = false;
    int leadStep = 0, fillIndex = -1;
    std::array<uint8_t, 16> accents{};
    int riffAccent = -1;
    Phase playingPhase() const {
        if (preview || p.tempoMode == FixedTempo) return Fixed;
        return p.lockTempo ? Locked : Tracking;
    }
    bool useClick() const {
        return !preview && p.style != Chugs && p.tempoMode == FixedTempo && p.metronome;
    }
    double tempoScale() const { return p.tempoMode == HalfTime ? .5 : 1.; }
    bool slowPulse() const { return p.tempoMode == HalfTime || (bpm > 0 && bpm < 100); }
    double lastInterval = 0, priorInterval = 0;
    float density = 0, strength = .65f, gate = .01f;
    float mixG = 0, mixD = 0, monitorClean = 0, monitorDrive = 0, mixWet = 0, smooth = 0;
    float limiter = 1, release = 0;
    float prevL = 0, prevR = 0;
    float punch = 0, drumPeak = 0, drumRelease = 0, drumGain = 1, drumAttack = 0;
    void drumBus(float &l, float &r);
    ADParams p = defaults;
    void hit(int drum, float velocity);
    void play(int drum, float velocity);
    void pick(float velocity);
    int sectionStyle(bool chorus) const {
        return chorus && p.chorusStyle >= 0 ? p.chorusStyle : verseStyle;
    }
    int kickStyle() const;
    void pickKick(float velocity);
    void listen();
    void leadKick(int i, int bar, float power, bool fill, bool backbeat);
    void smartKick(int i, int bar, float power, bool fill, bool backbeat);
    int cymbal(int i, int bar) const;
    int color(int drum, int beat, int sub, int bar);
    bool filling(int beat, int sub, int division) const;
    void playFill(int i, float power);
    void arrangedStep(int i, int bar);
    void drumStep(int i, int bar);
    void patternKick(int i, int bar, float power, bool fill);
    void changeStyle(int style);
    void grid();
    void startClock(double tempo, double origin);
    void mix(float &l, float &r);

  public:
    struct Readout {
        int phase = Waiting, beat = -1, bar = 0, style = Metalcore;
        int section = 0, sectionBars = 0;
        int feel = ADFeelRiff;
        bool sectionQueued = false, learned = false;
        bool lead = false, fillQueued = false;
        float bpm = 0, progress = 0;
        uint32_t picks = 0, hits[Count]{};
    } view;
    void reset(double rate, const Kit *samples, Observer *sink, bool demoMode = false);
    void rearm();
    void cueFill();
    void set(ADParams params);
    void strike(int drum);
    void render(float x, float &left, float &right, float &drumL, float &drumR,
                float wetL = 0, float wetR = 0, float modeled = 0);
    int64_t clock() const { return now; }
};
} // namespace ad
