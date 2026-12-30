#pragma once

#include "autochart/chart.hpp"
#include "autochart/extras.hpp"
#include "autochart/group_lights.hpp"
#include "autochart/stage.hpp"
#include "autochart/stage_colors.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

struct LevelInfo {
    std::string songName;
    std::string songSubName;
    std::string songAuthorName;
    std::string levelAuthorName;
    double beatsPerMinute = 120;
    double songDurationSeconds = 0;
    // Of everything that is not a note.
    int framesPerSecond = 100;
    std::string songFileName = "song.egg";
    std::string coverFileName = "cover.png";
    Stage stage = Stage::TheFirst;
    StageColors stageColors;
    // What the charts were drawn with.
    unsigned chartSeed = 0;
};

struct DifficultyChart {
    Difficulty difficulty = Difficulty::Easy;
    std::vector<Instant> instants;
    // One per instant.
    std::vector<double> instantBeats;
    ChartExtras extras;
    // What the chart was asked to have, if not the difficulty's own.
    std::optional<double> instantsPerSecond{};
};

double noteJumpSpeed(Difficulty difficulty);
double noteJumpSpeedAt(double density);

// Writes Info.dat and one v3 difficulty file per chart into an existing folder. All charts share the lights.
void writeLevelFiles(const std::filesystem::path& folder, const LevelInfo& info, const std::vector<DifficultyChart>& charts,
                     const std::vector<LightEvent>& lights);

// The same for a stage with group lights.
void writeLevelFiles(const std::filesystem::path& folder, const LevelInfo& info, const std::vector<DifficultyChart>& charts,
                     const GroupLights& lights);

constexpr std::size_t maxFolderNameBytes = 60;

// The name without characters a file or folder name cannot hold, cut to a bounded length.
std::string sanitizedFileName(const std::string& name, std::size_t maxBytes = maxFolderNameBytes);

// Renames the finished level into levelsRoot under a folder name that is not taken yet.
std::filesystem::path publishLevel(const std::filesystem::path& temporaryFolder, const std::filesystem::path& levelsRoot,
                                   const std::string& baseName);

}
