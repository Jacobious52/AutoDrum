#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int style;     // Metalcore, breakdown, thrash, blast, groove, kicks only
    int pedal;     // follow, smart, sixteenths
    int tempoMode; // auto, fixed, or half-time auto
    int monitor;   // off, clean, drive, Nano wet USB 3/4
    float bpm, threshold, energy, fills, humanize;
    float guitar, drums, kick, snare, cymbals, toms, punch;
    int lockTempo, metronome;
    float clickLevel;
} ADParams;

typedef struct {
    uint32_t id, transport, inputs, outputs, frames;
    double rate;
    char uid[512], name[512];
} ADDevice;

typedef struct {
    float input, output, tempo, progress, wet, drums;
    int status, beat, bar, lead;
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
    int style, pedal, bar, status, lead;
    float tempo, progress, wetPeak;
    float samples[AD_CLIP_FRAMES * 2];
} ADClipBlock;

typedef void *ADHandle;
int adDevices(ADDevice *list, int max, uint32_t *defaultOutput);
ADHandle adCreate(const char *kit);
void adDestroy(ADHandle h);
void adSet(ADHandle h, ADParams p);
void adStrike(ADHandle h, int instrument);
void adRearm(ADHandle h);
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
