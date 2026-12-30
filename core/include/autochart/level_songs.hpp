#pragma once

#include "autochart/chart.hpp"

#include <filesystem>
#include <string>
#include <vector>

// The songs of levels that others made, so that more difficulties can be generated for them.
namespace autochart {

struct LevelContent {
    std::string title;
    std::string artist;
    // Empty if the level has no such file.
    std::filesystem::path song;
    std::filesystem::path cover;
    // Those for two sabers, from easy to hard.
    std::vector<Difficulty> difficulties;
};

// Throws UserError if the level's Info.dat cannot be read.
LevelContent readLevelContent(const std::filesystem::path& levelFolder);

// Such as "This map has Hard, Expert+". Empty without difficulties.
std::string existingDifficultiesText(const std::vector<Difficulty>& difficulties);

// Copies the song of a level, and its cover, into the folder with songs and names it after the level, so that a level
// can be generated for it. Returns the copy. One that is already there stays as it is. Throws UserError.
std::filesystem::path takeSong(const std::filesystem::path& levelFolder, const std::filesystem::path& songFolder);

}
