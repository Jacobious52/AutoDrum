#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Persisted IDs are independent of the order of the style picker.
enum {
    ADStyleMetalcore = 0, ADStyleBreakdown, ADStyleThrash, ADStyleBlast, ADStyleGroove,
    ADStyleChugs, ADStyleBritish, ADStyleGallop, ADStyleReverse, ADStyleRock, ADStyleHardRock,
    ADStylePunk, ADStyleNewWave, ADStyleFunk, ADStyleShuffle, ADStyleReggae, ADStyleCount
};
enum { ADFeelRiff = 0, ADFeelMuted, ADFeelOpen, ADFeelSpace };
enum { ADManual = 0, ADHeavyRock, ADAllStyles, ADMetalOnly };
// What the guitar played to earn the current style. No UI strings, heap
// allocations or recording of the input are needed on the audio thread.
enum {
    ADListening = 0, ADSpaced, ADPocket, ADMutedRun, ADOpenChords, ADStraight,
    ADForward, ADReverse, ADDrive, ADRapid, ADSwing, ADOffbeats, ADChops
};

typedef struct {
    int style;     // ADStyle IDs above
    int pedal;     // follow, smart, sixteenths, band
    int tempoMode; // auto, fixed, or half-time auto
    int monitor;   // off, input, NAM A2, hardware FX return
    float bpm, threshold, energy, fills, humanize;
    float guitar, drums, kick, snare, cymbals, toms, punch;
    int lockTempo, metronome;
    float clickLevel;
    int clipGuitar; // 1 = guitar input, 2 = NAM, 3 = FX return
    float ampDrive, ampGate, ampPresence; // dB, independent of the pick detector
    int sectionMode, chorusStyle; // 0 off, 1 listen, or bars per part. -1 lifts the verse style.
    int autoStyle, holdStyle; // style range, transient hold for this performance
} ADParams;

typedef struct {
    uint32_t id, transport, inputs, outputs, frames;
    double rate;
    char uid[512], name[512];
} ADDevice;

typedef struct {
    float input, output, tempo, progress, wet, drums;
    int status, beat, bar, lead, style, fillQueued, feel;
    int section, sectionBars, sectionQueued, learned; // 0 off, 1 verse, 2 chorus
    int styleReason, nextStyle; // -1 when no change is expected
    uint32_t picks, hits[11], callbacks, errors;
    uint32_t frames, rate, dropped;
    double takeSeconds;
} ADStats;

// A bounded, interleaved stereo copy for the movie writer. hostEnd is in
// mach absolute time units at the end of the block. first is sample time.
#define AD_CLIP_FRAMES 256
typedef struct {
    uint64_t hostEnd, first;
    uint32_t count, hits[11];
    int style, pedal, bar, status, lead, section, feel;
    float tempo, progress, wetPeak;
    float samples[AD_CLIP_FRAMES * 2];
} ADClipBlock;

typedef void *ADHandle;
int adDevices(ADDevice *list, int max, uint32_t *defaultOutput);
// Optional hardware label for a one-based Core Audio channel.
int adChannelName(uint32_t device, int isInput, int channel, char *text, uint32_t size);
ADHandle adCreate(const char *kit);
void adDestroy(ADHandle h);
void adSet(ADHandle h, ADParams p);
void adStrike(ADHandle h, int instrument);
void adRearm(ADHandle h);
void adFill(ADHandle h);
// Kick pattern in the first bar, least significant bit first.
uint16_t adKickPattern(int style);
// Route changes are made while stopped. fxFirst is zero-based or -1.
// A mono output can target one physical channel on a multichannel interface.
void adRoute(ADHandle h, int fxFirst, int fxStereo, int monoOutput, int cabinet, int lite);
// mode 0 = audition only, 1 = preview, 2 = live
int adStart(ADHandle h, int mode, uint32_t inId, int channel, uint32_t outId, int pair, int frames);
void adStop(ADHandle h);
ADStats adStats(ADHandle h);
const char *adError(ADHandle h);
int adRecord(ADHandle h, const char *path);
int adEndRecord(ADHandle h);
int adClipReady(ADHandle h);
int adClipBegin(ADHandle h, float wetGain, float drumGain);
void adClipEnd(ADHandle h);
int adClipRead(ADHandle h, ADClipBlock *block);
uint32_t adClipLost(ADHandle h);
int adMidi(ADHandle h, int enabled);

#ifdef __cplusplus
}
#endif
