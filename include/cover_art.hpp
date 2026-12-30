#pragma once

#include "autochart/stage_colors.hpp"

#include <filesystem>
#include <vector>

namespace autochart {

// Writes the song's cover, scaled for the game: the image beside the song, else the one inside the song file.
// Returns false if there is none.
bool writeCover(const std::filesystem::path& song, const std::filesystem::path& destination);

// Writes a smaller copy of the image, for long lists. Returns false if the image cannot be read.
bool writeSmallCover(const std::filesystem::path& image, const std::filesystem::path& destination);

// Writes the song's cover into the folder and returns it, or the mod's own if the song has none.
std::filesystem::path prepareCover(const std::filesystem::path& song, const std::filesystem::path& folder);

// A small copy of the cover's picture. Empty for the mod's own cover, which says nothing about the song.
std::vector<Color> coverPixels(const std::filesystem::path& cover);

}
