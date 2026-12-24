#pragma once

#include "autochart/cancellation.hpp"

#include <cstddef>
#include <filesystem>
#include <span>
#include <vector>

namespace autochart {

struct StereoAudio {
    int sampleRate = 0;
    // 1 when the source is mono; left and right then hold the same samples.
    int channelCount = 2;
    std::vector<float> left;
    std::vector<float> right;

    double durationSeconds() const;
};

// Where a song's preview starts: past the intro, and early enough to be played in full.
double previewStart(double songSeconds, double previewSeconds);

// Left and right samples in turn.
std::vector<float> interleaved(const StereoAudio& audio);

// Appends interleaved samples; of more than two channels only the first two are kept.
void appendInterleaved(StereoAudio& audio, std::span<const float> samples, int sourceChannelCount);

// Android's AudioFormat encoding numbers, as media decoders report them.
enum class PcmEncoding { Int16 = 2, Int8 = 3, Float = 4, Int24 = 21, Int32 = 22 };

// Appends raw little-endian PCM. Returns false for an encoding it cannot read.
bool appendPcm(StereoAudio& audio, std::span<const std::byte> bytes, PcmEncoding encoding, int sourceChannelCount);

class AudioDecoder {
public:
    virtual ~AudioDecoder() = default;
    virtual StereoAudio decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) = 0;
};

}
