#pragma once

#include <onnxruntime_cxx_api.h>

#include <filesystem>
#include <span>
#include <vector>

namespace autochart {

struct EncodedWindow {
    // One per encoder input frame.
    std::vector<float> onsetProbabilities;
    std::vector<float> beatProbabilities;
    // What the encoder heard, one row per position; the lights and extras models go on from it.
    std::vector<float> memory;
    Ort::Value crossKeys{nullptr};
    Ort::Value crossValues{nullptr};
};

// The attention cache of a decoder sequence in progress; null before the first token.
struct DecoderCache {
    Ort::Value keys{nullptr};
    Ort::Value values{nullptr};
};

// The three exported graphs. Inputs and outputs are named as in the files. Each may run on several threads at
// the same time. The threads given are the encoder's: the other two gain nothing from more than one.
class OnnxGraphs {
public:
    OnnxGraphs(const std::filesystem::path& directory, bool quantized, int threadCount);

    // All left samples, then all right ones, each (frames - 1) * hopLength + fftSize long. Returns every
    // frame's mel and balance bands.
    std::vector<float> listen(std::span<float> stereoSamples);

    EncodedWindow encode(std::span<float> featureWindow, int bands, float instantsPerSecond);

    // Appends the tokens to the sequence. Returns the scores of what follows the last one.
    std::vector<float> decode(EncodedWindow& window, DecoderCache& cache, std::span<const int> tokens);

private:
    Ort::Session features;
    Ort::Session encoder;
    Ort::Session decoder;
};

}
