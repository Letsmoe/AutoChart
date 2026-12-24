#pragma once

#include "autochart/cancellation.hpp"

#include <cstddef>
#include <vector>

namespace autochart {

// Polyphase Blackman-windowed sinc resampling.
class Resampler {
public:
    Resampler(int sourceRate, int targetRate);

    std::size_t outputLength(std::size_t inputLength) const;
    std::vector<float> resample(const std::vector<float>& input, const CancellationToken& cancellation) const;

private:
    float outputSample(const std::vector<float>& input, std::size_t outputIndex) const;
    std::vector<float> phaseKernel(int phase, double cutoff) const;

    int upFactor = 1;
    int downFactor = 1;
    int halfWidth = 0;
    std::vector<std::vector<float>> phaseKernels;
};

}
