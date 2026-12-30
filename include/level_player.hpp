#pragma once

#include "autochart/chart.hpp"
#include "autochart/community_levels.hpp"
#include "autochart/level_run.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

// Main thread only.
namespace autochart {

// What happens to a level that was asked to start. Either onNotStarted is called, or onStarted and later onEnded,
// unless isStillWanted says no before.
struct LevelListener {
    std::function<bool()> isStillWanted;
    std::function<void()> onStarted;
    // With the result in words; empty for a level that was left.
    std::function<void(const PlayedLevel&, const std::string&)> onEnded;
    // The reason is empty if the player left the menu.
    std::function<void(const std::string&)> onNotStarted;
};

// Makes SongCore load the levels it does not know yet.
void loadNewLevels();

// Starts the level from the mod's menu with the player's own settings, loading it first if needed. The menu
// is there again when the level ends. onMessage gets the result, or why the level did not start. With a dare the
// result of a cleared level says whether its score was beaten.
void playLevel(const std::filesystem::path& levelFolder, Difficulty difficulty, const std::function<void(const std::string&)>& onMessage,
               const std::optional<RaceOpponent>& dare = std::nullopt);

// The same for a caller that needs to know how it went. False while another level is being started.
bool startLevelFor(const std::filesystem::path& levelFolder, Difficulty difficulty, const LevelListener& listener);

bool wasPlayed(const std::filesystem::path& levelFolder, Difficulty difficulty);

// The best score, or that there is none yet.
std::string scoreText(const std::filesystem::path& levelFolder, Difficulty difficulty);

}
