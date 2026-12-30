#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace ad {
// The device profile is resolved by the UI. The HAL receives only explicit,
// zero-based channel numbers and never needs to identify a pedal by name.
struct Channels {
    int fxFirst = -1;
    bool fxStereo = false, monoOutput = false;
    int count() const { return fxFirst < 0 ? 1 : fxStereo ? 3 : 2; }
    bool valid(int channel, int inputs) const {
        if (channel < 0 || channel >= inputs || fxFirst < -1 || fxFirst >= inputs)
            return false;
        if (fxFirst < 0)
            return true;
        return fxFirst != channel && (!fxStereo || (fxFirst + 1 < inputs && fxFirst + 1 != channel));
    }
    std::array<int32_t, 3> map(int channel) const {
        return {channel, fxFirst, fxStereo ? fxFirst + 1 : -1};
    }
    std::vector<int32_t> speakers(int first, int outputs) const {
        const bool mono = outputs == 1 || monoOutput;
        if (first < 0 || first >= outputs - int(!mono))
            return {};
        std::vector<int32_t> map(outputs, -1);
        map[first] = 0;
        if (!mono)
            map[first + 1] = 1;
        return map;
    }
};
} // namespace ad
