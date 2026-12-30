#pragma once

#include "autochart/song_library.hpp"

#include <nlohmann/json.hpp>

#include <string>

namespace autochart::pc {

// Throws UserError for an unknown name.
Difficulty difficultyNamed(const std::string& name);

// Reads {"difficulty": "Hard", "density": 2.5, "without": "bombs walls", "stage": "Big Mirror"}. An empty stage, or one
// this version does not know, leaves the choice to the song, and a density of 0 to the difficulty.
LevelSettings levelSettings(const nlohmann::json& request);

}
