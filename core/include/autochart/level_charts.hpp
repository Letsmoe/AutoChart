#pragma once

#include "autochart/chart.hpp"

#include <filesystem>
#include <vector>

namespace autochart {

// A two saber difficulty of a level on the headset.
struct LevelChart {
    Difficulty difficulty = Difficulty::Easy;
    int noteCount = 0;
};

// The difficulties that can be started: the song and the difficulty's file are there and readable, and no other mod
// is required. Easiest first. Empty for a folder that holds no such level.
std::vector<LevelChart> readLevelCharts(const std::filesystem::path& folder);

bool canStartChart(const std::filesystem::path& folder, Difficulty difficulty);

// The level's picture; empty without one.
std::filesystem::path levelCoverFile(const std::filesystem::path& folder);

}
