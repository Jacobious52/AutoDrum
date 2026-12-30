#pragma once
#include "Bridge.h"
#include <filesystem>
#include <memory>

namespace ad {
// Construct and prewarm on the control thread. The render thread only sees
// a fixed-size model, filter bank and sample-rate converters.
class Amp {
    struct State;
    std::unique_ptr<State> state;

  public:
    Amp();
    ~Amp();
    bool prepare(const std::filesystem::path &model, const std::filesystem::path &cabs,
                 double rate, int cabinet, bool lite);
    void process(const float *in, float *out, int n, const ADParams &p);
};
} // namespace ad
