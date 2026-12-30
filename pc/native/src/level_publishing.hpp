#pragma once

#include <filesystem>
#include <string>

namespace autochart::pc {

// Like publishLevel, and also when the game's levels lie on another drive than the mod's files. Throws UserError.
std::filesystem::path publishLevelAnywhere(const std::filesystem::path& temporaryFolder, const std::filesystem::path& levelsRoot,
                                           const std::string& baseName);

}
