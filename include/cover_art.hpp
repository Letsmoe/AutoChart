#pragma once

#include "autochart/stage_colors.hpp"

#include <filesystem>
#include <vector>

namespace autochart {

// Writes the song's cover, scaled for the game, into the folder and returns it. The cover is the image beside
// the song, else the one inside the song file, else the mod's own.
std::filesystem::path prepareCover(const std::filesystem::path& song, const std::filesystem::path& folder);

// A small copy of the cover's picture. Empty for the mod's own cover, which says nothing about the song.
std::vector<Color> coverPixels(const std::filesystem::path& cover);

// Crops an image file to a square, scaled for the game. Files that are not images stay as they are.
void makeCoverSquare(const std::filesystem::path& image);

}
