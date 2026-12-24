#include "autochart/audio.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace autochart {

double StereoAudio::durationSeconds() const {
    if (sampleRate <= 0) {
        return 0;
    }
    return static_cast<double>(left.size()) / sampleRate;
}

double previewStart(double songSeconds, double previewSeconds) {
    return std::clamp(songSeconds - previewSeconds, 0.0, songSeconds / 3);
}

std::vector<float> interleaved(const StereoAudio& audio) {
    std::vector<float> samples;
    samples.reserve(2 * audio.left.size());
    for (std::size_t index = 0; index < audio.left.size(); index++) {
        samples.push_back(audio.left[index]);
        samples.push_back(audio.right[index]);
    }
    return samples;
}

void appendInterleaved(StereoAudio& audio, std::span<const float> samples, int sourceChannelCount) {
    std::size_t rightOffset = 0;
    if (sourceChannelCount > 1) {
        rightOffset = 1;
    }
    for (std::size_t start = 0; start + sourceChannelCount <= samples.size(); start += sourceChannelCount) {
        audio.left.push_back(samples[start]);
        audio.right.push_back(samples[start + rightOffset]);
    }
}

namespace {

std::size_t bytesPerSample(PcmEncoding encoding) {
    switch (encoding) {
        case PcmEncoding::Int8:
            return 1;
        case PcmEncoding::Int16:
            return 2;
        case PcmEncoding::Int24:
            return 3;
        case PcmEncoding::Float:
        case PcmEncoding::Int32:
            return 4;
    }
    return 0;
}

float sampleAt(const std::byte* bytes, PcmEncoding encoding) {
    if (encoding == PcmEncoding::Float) {
        float value = 0;
        std::memcpy(&value, bytes, sizeof(value));
        return value;
    }
    // 8 bit PCM is unsigned.
    if (encoding == PcmEncoding::Int8) {
        return (std::to_integer<int>(bytes[0]) - 128) / 128.0f;
    }
    // Wider integers: left align into 32 bits so the sign comes out right.
    const std::size_t width = bytesPerSample(encoding);
    std::uint32_t aligned = 0;
    for (std::size_t index = 0; index < width; index++) {
        aligned |= std::to_integer<std::uint32_t>(bytes[index]) << (8 * (4 - width + index));
    }
    return static_cast<std::int32_t>(aligned) / 2147483648.0f;
}

}

bool appendPcm(StereoAudio& audio, std::span<const std::byte> bytes, PcmEncoding encoding, int sourceChannelCount) {
    const std::size_t width = bytesPerSample(encoding);
    if (width == 0 || sourceChannelCount <= 0) {
        return false;
    }
    std::vector<float> samples(bytes.size() / width);
    for (std::size_t index = 0; index < samples.size(); index++) {
        samples[index] = sampleAt(bytes.data() + index * width, encoding);
    }
    appendInterleaved(audio, samples, sourceChannelCount);
    return true;
}

}
