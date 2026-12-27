#pragma once

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace autochart {

// Unpacks a level's zip into the folder, which is created. The archive is not trusted: it may only hold the
// kinds of files a level has, side by side and of a bounded size. Throws UserError for any other.
void unpackLevel(std::span<const std::byte> archive, const std::filesystem::path& folder);

// The files in the folder that belong to a level, sorted by name.
std::vector<std::filesystem::path> levelFiles(const std::filesystem::path& folder);

// The zip of the level's files.
std::string packLevel(const std::filesystem::path& folder);

// Another one after any change to the level. Of the song only the size counts.
std::string levelContentHash(const std::filesystem::path& folder);

}
