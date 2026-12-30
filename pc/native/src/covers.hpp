#pragma once

#include "autochart/stage_colors.hpp"

#include <filesystem>
#include <vector>

namespace autochart::pc {

// Writes the song's cover, from the picture beside it or the one inside it, as a small square JPEG.
// Returns false if the song has none that can be read.
bool writeCover(const std::filesystem::path& song, const std::filesystem::path& destination);

// A small copy of the picture, for its colours. Empty if it cannot be read.
std::vector<Color> coverPixels(const std::filesystem::path& cover);

}
