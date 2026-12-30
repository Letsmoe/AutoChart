#pragma once

#include "autochart/accessibility.hpp"

#include <string>

// The switches for one hand, sitting and not crouching, and the runs they change. Main thread only.
namespace autochart {

// Said wherever a changed run shows up.
inline const std::string notCountedText = "Changed level: this run doesn't count";

// Remembered between starts of the game.
AccessibleOptions accessibleOptions();
void setAccessibleOptions(const AccessibleOptions& options);

// Whether the level that runs, or ran last, was changed. Its score must not count anywhere.
bool isRunChanged();

// Changes every standard level as it starts, and keeps its score out of the game's records and leaderboards.
void installAccessibleRuns();

}
