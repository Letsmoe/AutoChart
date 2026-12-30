#pragma once

#include "autochart/chart_model.hpp"
#include "model/manifest.hpp"
#include "model/onnx_graphs.hpp"
#include "model/song_features.hpp"

#include <optional>
#include <vector>

namespace autochart {

// The encoder's output of every window of a song, margins included.
using SongMemory = std::vector<std::vector<float>>;

struct ChartedSong {
    // Notes only.
    ModelChart chart;
    SongMemory memory;
};

// Charts a whole song window by window: the encoder's onset peaks fix when notes come, and the decoder,
// prompted with the previous window's notes, chooses each hand's note. Of a continuation it only writes the span; the
// chart also holds the given notes.
ChartedSong chartSong(const SongFeatures& features, const DifficultySpec& spec, const Manifest& manifest, OnnxGraphs& graphs,
                      GenerationContext& context, unsigned seed, const std::optional<Continuation>& continuation = std::nullopt);

}
