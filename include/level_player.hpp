#pragma once

#include "autochart/chart.hpp"

#include <filesystem>
#include <functional>
#include <string>

// Main thread only.
namespace autochart {

// Makes SongCore load the levels it does not know yet.
void loadNewLevels();

// Starts the level from the mod's menu with the player's own settings, loading it first if needed. The menu
// is there again when the level ends. onMessage gets the result, or why the level did not start.
void playLevel(const std::filesystem::path& levelFolder, Difficulty difficulty, const std::function<void(const std::string&)>& onMessage);

bool wasPlayed(const std::filesystem::path& levelFolder, Difficulty difficulty);

// The best score, or that there is none yet.
std::string scoreText(const std::filesystem::path& levelFolder, Difficulty difficulty);

}
