#pragma once

#include "decoration/light_elements.hpp"

#include <filesystem>

namespace autochart {

// The show of a difficulty, by the name of its beatmap file in the level's folder, such as "ExpertStandard.dat".
// It stands next to it in "ExpertStandard.elements.dat". That file may also name another difficulty that has the
// same show. Without a file the show is empty. Throws UserError.
ElementShow showOf(const std::filesystem::path& levelFolder, const std::string& beatmapFile);

// Any file of a level by its name, without regard to case. Empty if the folder has none.
std::string readLevelFile(const std::filesystem::path& levelFolder, std::string_view name);

}
