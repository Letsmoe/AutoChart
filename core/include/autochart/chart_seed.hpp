#pragma once

#include "autochart/song_library.hpp"

#include <filesystem>

namespace autochart {

unsigned randomSeed();

// The seed of the song's newest level at this difficulty and density, whatever its stage and extras, so that a level with
// other settings gets the same notes. A random one if there is no such level.
unsigned seedLike(const std::filesystem::path& levelsRoot, const std::filesystem::path& song, const LevelSettings& settings);

}
