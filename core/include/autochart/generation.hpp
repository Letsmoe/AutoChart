#pragma once

#include "autochart/chart_model.hpp"
#include "autochart/stage.hpp"
#include "autochart/stage_colors.hpp"
#include "autochart/tempo.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

struct StageTimings {
    double decodeSeconds = 0;
    ModelTimings model;
    // Includes waiting for the song file.
    double writeSeconds = 0;
    // The song file is written while the model works.
    double audioEncodeSeconds = 0;
    double totalSeconds = 0;
};

struct GenerationRequest {
    std::filesystem::path songPath;
    ChartRequest charts;
    // Created and filled with the level.
    std::filesystem::path levelFolder;
    std::filesystem::path coverPath;
    // The cover's picture, for the stage's colours. Without it the stage has the game's usual ones.
    std::vector<Color> coverPixels;
    // The one that fits the song if none is given.
    std::optional<Stage> stage;
};

struct GenerationResult {
    std::string songName;
    double songDurationSeconds = 0;
    std::size_t noteCount = 0;
    Stage stage = Stage::TheFirst;
    StageTimings timings;
};

GenerationResult generateLevel(const GenerationRequest& request, AudioDecoder& decoder, ChartModel& model, const TempoFitter& tempoFitter,
                               const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
