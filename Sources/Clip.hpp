#pragma once
#include "Jam.hpp"
#include "Pipe.hpp"
#include <thread>

namespace ad {
// One producer on the HAL input thread, one consumer on the movie queue.
// Stopping the tap leaves the queue readable until the file is finalized.
class ClipTap {
    Queue<ADClipBlock, 2048> queue;
    std::atomic<bool> enabled{false}, writing{false};
    ADClipBlock block{};
    uint64_t total = 0;
    int selected = 1;
    float guitar = 0, drums = 0;

  public:
    std::atomic<uint32_t> lost{0};
    bool active() const { return enabled; }
    int source() const { return selected; }
    void start(float wetGain, float drumGain, int source = 3) {
        selected = source;
        queue.reset();
        lost = 0;
        total = 0;
        guitar = wetGain;
        drums = drumGain;
        enabled = true;
    }
    void stop() {
        enabled = false;
        while (writing)
            std::this_thread::yield();
    }
    bool read(ADClipBlock &b) { return queue.pop(b); }

    bool begin() {
        if (!enabled.load(std::memory_order_relaxed))
            return false;
        writing = true;
        if (!enabled) {
            writing = false;
            return false;
        }
        block.count = 0;
        block.wetPeak = 0;
        return true;
    }
    // Only the chosen guitar source and isolated drums enter the clip.
    // Monitor gain and click stay local. Limit after adding voice.
    bool append(float wl, float wr, float dl, float dr) {
        block.wetPeak = std::max({block.wetPeak, std::abs(wl), std::abs(wr)});
        block.samples[2 * block.count] = guitar * wl + drums * dl;
        block.samples[2 * block.count + 1] = guitar * wr + drums * dr;
        return ++block.count == AD_CLIP_FRAMES;
    }
    void flush(uint64_t hostEnd, const Jam::Readout &state, const ADParams &params) {
        if (!block.count)
            return;
        block.hostEnd = hostEnd;
        block.first = total;
        total += block.count;
        // A style change may be waiting for the next bar. Capture what was heard.
        block.style = state.style;
        block.section = state.section;
        block.feel = state.feel;
        block.pedal = state.style == Chugs ? Follow : params.pedal;
        block.bar = state.bar;
        block.lead = state.lead;
        block.status = state.phase;
        block.tempo = state.bpm;
        block.progress = state.progress;
        std::copy_n(state.hits, Count, block.hits);
        if (!queue.push(block))
            lost += block.count;
        block.count = 0;
        block.wetPeak = 0;
    }
    void end() { writing = false; }
};
} // namespace ad
