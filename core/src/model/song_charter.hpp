#pragma once

#include "autochart/chart_model.hpp"
#include "model/event_graphs.hpp"
#include "model/manifest.hpp"
#include "model/onnx_graphs.hpp"
#include "model/song_features.hpp"

namespace autochart {

// Everything loaded from a model directory.
struct LoadedModel {
    explicit LoadedModel(const ModelOptions& options);

    ModelOptions options;
    Manifest manifest;
    OnnxGraphs notes;
    EventGraphs lights;
    EventGraphs extras;
};

// Notes and extras for every requested difficulty, and the light shows they share.
SongCharts chartAll(const SongFeatures& features, const ChartRequest& request, LoadedModel& model, GenerationContext& context);

}
