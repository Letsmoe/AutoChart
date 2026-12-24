#include "autochart/resampler.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace autochart {
namespace {

// More zero crossings give a steeper low-pass.
constexpr int sincZeroCrossings = 16;
// Low-pass edge as a fraction of the lower Nyquist frequency.
constexpr double cutoffFraction = 0.95;
constexpr std::size_t samplesPerCancellationCheck = 1 << 14;

double sinc(double value) {
    if (value == 0.0) {
        return 1.0;
    }
    return std::sin(std::numbers::pi * value) / (std::numbers::pi * value);
}

double blackman(double relativePosition) {
    if (relativePosition <= -1.0 || relativePosition >= 1.0) {
        return 0.0;
    }
    return 0.42 + 0.5 * std::cos(std::numbers::pi * relativePosition) + 0.08 * std::cos(2 * std::numbers::pi * relativePosition);
}

}

Resampler::Resampler(int sourceRate, int targetRate) {
    if (sourceRate <= 0 || targetRate <= 0) {
        throw std::invalid_argument("Sample rates must be positive");
    }
    const int divisor = std::gcd(sourceRate, targetRate);
    upFactor = targetRate / divisor;
    downFactor = sourceRate / divisor;
    const double cutoff = std::min(1.0, static_cast<double>(upFactor) / downFactor) * cutoffFraction;
    halfWidth = static_cast<int>(std::ceil(sincZeroCrossings / cutoff));
    for (int phase = 0; phase < upFactor; phase++) {
        phaseKernels.push_back(phaseKernel(phase, cutoff));
    }
}

std::size_t Resampler::outputLength(std::size_t inputLength) const {
    return static_cast<std::size_t>(static_cast<long long>(inputLength) * upFactor / downFactor);
}

std::vector<float> Resampler::resample(const std::vector<float>& input, const CancellationToken& cancellation) const {
    if (upFactor == downFactor) {
        return input;
    }
    std::vector<float> output(outputLength(input.size()));
    for (std::size_t index = 0; index < output.size(); index++) {
        if (index % samplesPerCancellationCheck == 0) {
            cancellation.throwIfCancelled();
        }
        output[index] = outputSample(input, index);
    }
    return output;
}

float Resampler::outputSample(const std::vector<float>& input, std::size_t outputIndex) const {
    const long long position = static_cast<long long>(outputIndex) * downFactor;
    const long long baseIndex = position / upFactor;
    const std::vector<float>& kernel = phaseKernels[position % upFactor];
    const long long firstInputIndex = baseIndex - halfWidth + 1;
    const long long firstTap = std::max(0LL, -firstInputIndex);
    const long long lastTap = std::min<long long>(kernel.size(), static_cast<long long>(input.size()) - firstInputIndex);

    float sum = 0;
    for (long long tap = firstTap; tap < lastTap; tap++) {
        sum += kernel[tap] * input[firstInputIndex + tap];
    }
    return sum;
}

// Taps for input samples baseIndex - halfWidth + 1 .. baseIndex + halfWidth, normalized to unit gain at DC.
std::vector<float> Resampler::phaseKernel(int phase, double cutoff) const {
    const double fraction = static_cast<double>(phase) / upFactor;
    std::vector<double> taps(2 * halfWidth);
    for (int tap = 0; tap < 2 * halfWidth; tap++) {
        const double offset = halfWidth - 1 - tap + fraction;
        taps[tap] = cutoff * sinc(cutoff * offset) * blackman(offset / halfWidth);
    }
    const double gain = std::accumulate(taps.begin(), taps.end(), 0.0);
    std::vector<float> kernel(taps.size());
    for (std::size_t tap = 0; tap < taps.size(); tap++) {
        kernel[tap] = static_cast<float>(taps[tap] / gain);
    }
    return kernel;
}

}
