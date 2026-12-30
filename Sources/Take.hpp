#pragma once
#include "Jam.hpp"
#include "Pipe.hpp"
#include <thread>
#include <fstream>
#include <string>

namespace ad {
struct Frame {
    float input, l, r;
};
struct Take {
    Queue<Frame, 262144> audio;
    Queue<Hit, 4096> hits;
    std::atomic<bool> enabled{false}, writing{false}, done{false};
    std::atomic<uint32_t> lost{0};
    std::atomic<int64_t> length{0};
    std::thread worker;
    std::string path;
    int rate = 0;
    float tempo = 120;
    std::ofstream di, drums;
    bool ok = true;
    int64_t origin = -1;

    bool start(const std::string &dir, int sampleRate, float bpm);
    bool stop();
    void consume();
    void begin(int64_t now) {
        if (!enabled.load(std::memory_order_relaxed))
            return;
        writing = true;
        if (!enabled)
            writing = false;
        else if (origin < 0)
            origin = now;
    }
    void end() {
        if (writing.load(std::memory_order_relaxed))
            writing = false;
    }
    void note(Hit h) {
        if (writing.load(std::memory_order_relaxed)) {
            h.frame -= origin;
            if (!hits.push(h))
                ++lost;
        }
    }
    void frame(Frame f) {
        if (writing.load(std::memory_order_relaxed) && !audio.push(f))
            ++lost;
    }
    ~Take() { stop(); }
};
} // namespace ad
