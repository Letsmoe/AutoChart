#pragma once

#include "autochart/audio.hpp"
#include "autochart/chart_model.hpp"
#include "autochart/stage_colors.hpp"

#include <filesystem>
#include <vector>

namespace autochart {

// Charts a song at every difficulty and writes the charts and what they are based on into a folder:
//     inspection.json      length of the song, model version and the thresholds behind the charts; the fitting
//                          stage and its colours, the song's parts, and its light show
//     <Difficulty>.json    the instants, arcs, chains, bombs, walls and the light show, the model's onset
//                          and beat confidence per frame, and the note speed
//     spectrogram.bin      mel levels as bytes, one row of bands per frame, quiet 0 to loud 255
void inspectSong(const StereoAudio& audio, const std::vector<Color>& coverPixels, const ModelOptions& options,
                 const std::filesystem::path& folder, const CancellationToken& cancellation, const ProgressCallback& reportProgress);

}
