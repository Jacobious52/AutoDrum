#pragma once
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ad {
// A single producer / single consumer queue. Only one thread ever writes a
// given index. Both indices may wrap; the capacity is a power of two.
template <class T, uint32_t N> struct Queue {
    static_assert((N & (N - 1)) == 0);
    std::array<T, N> data;
    alignas(64) std::atomic<uint32_t> head{0}, tail{0};
    uint32_t available() const {
        return head.load(std::memory_order_acquire) - tail.load(std::memory_order_acquire);
    }
    void reset() {
        head = 0;
        tail = 0;
    }
    bool push(const T &x) {
        auto h = head.load(std::memory_order_relaxed);
        if (h - tail.load(std::memory_order_acquire) >= N)
            return false;
        data[h & (N - 1)] = x;
        head.store(h + 1, std::memory_order_release);
        return true;
    }
    bool pop(T &x) {
        auto t = tail.load(std::memory_order_relaxed);
        if (head.load(std::memory_order_acquire) == t)
            return false;
        x = data[t & (N - 1)];
        tail.store(t + 1, std::memory_order_release);
        return true;
    }
};
struct Stereo {
    float l, r;
};

// The Nano and the Mac DAC have independent oscillators, even at 48 kHz.
// Interpolate across their clocks and slowly correct the buffer fill level.
struct Pipe {
    static constexpr uint32_t size = 65536, mask = size - 1;
    Queue<Stereo, size> q;
    double ratio = 1, frac = 0, bias = 0, avg = 0;
    int block = 0;
    bool primed = false;
    void reset(double input, double output, int inputFrames) {
        q.reset();
        ratio = input / output;
        block = inputFrames;
        frac = avg = bias = 0;
        primed = false;
    }
    bool send(const Stereo *x, uint32_t frames) {
        auto h = q.head.load(std::memory_order_relaxed);
        if (h - q.tail.load(std::memory_order_acquire) + frames > size)
            return false;
        for (uint32_t i = 0; i < frames; i++)
            q.data[(h + i) & mask] = x[i];
        q.head.store(h + frames, std::memory_order_release);
        return true;
    }
    bool receive(float *l, float *r, uint32_t n) {
        auto t = q.tail.load(std::memory_order_relaxed);
        uint32_t avail = q.head.load(std::memory_order_acquire) - t;
        double want = n * ratio;
        double target = want + block * 1.36 + 2;
        if (avail > target + std::max(2. * block, 2. * want)) {
            t += avail - uint32_t(target);
            avail = uint32_t(target);
            frac = avg = bias = 0;
        }
        if (!primed && avail >= want + std::max(1., block * 1.04))
            primed = true;
        double error = std::clamp((avail - target) / std::max(32., double(block)), -1., 1.);
        avg += .023 * (error - avg);
        bias = std::clamp(bias + avg * .000001, -.001, .001);
        double rate = ratio * (1. + std::clamp(avg * .0015 + bias, -.003, .003));
        if (!primed || avail < unsigned(std::max(frac + (n - 1) * rate + 2, frac + n * rate))) {
            std::fill_n(l, n, 0);
            std::fill_n(r, n, 0);
            bool ok = !primed;
            primed = false;
            frac = avg = bias = 0;
            return ok;
        }
        for (uint32_t i = 0; i < n; i++) {
            auto idx = uint32_t(frac);
            float f = frac - idx;
            auto a = q.data[(t + idx) & mask], b = q.data[(t + idx + 1) & mask];
            l[i] = a.l + (b.l - a.l) * f;
            r[i] = a.r + (b.r - a.r) * f;
            frac += rate;
        }
        q.tail.store(t + uint32_t(frac), std::memory_order_release);
        frac -= uint32_t(frac);
        return true;
    }
};
} // namespace ad
