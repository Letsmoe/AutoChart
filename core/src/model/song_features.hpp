#pragma once

#include "autochart/audio.hpp"
#include "autochart/chart_model.hpp"
#include "model/manifest.hpp"
#include "model/onnx_graphs.hpp"

#include <vector>

namespace autochart {

// What the model hears of a song: frame i's mel and balance bands start at i * (melBands + balanceBands).
struct SongFeatures {
    std::vector<float> values;
    int frameCount = 0;
    int melBands = 0;
    int balanceBands = 0;
    float silentMel = 0;

    int bands() const {
        return melBands + balanceBands;
    }

    // spanFrames frames from firstFrame; frames outside the song are silent.
    std::vector<float> span(int firstFrame, int spanFrames) const;
};

// Both channels at the model's sample rate, and as loud as in training: there ffmpeg made the songs stereo,
// which puts a mono song on both sides at 1 / sqrt(2) of its level.
StereoAudio trainingAudio(const StereoAudio& audio, int sampleRate, const CancellationToken& cancellation);

// Takes the training audio. Computed in chunks, workerCount at a time; equal to one pass.
SongFeatures computeFeatures(const StereoAudio& audio, const AudioSpec& spec, OnnxGraphs& graphs, int workerCount,
                             GenerationContext& context);

}
