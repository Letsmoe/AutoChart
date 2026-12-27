#pragma once

#include "autochart/song_sync.hpp"

#include <filesystem>
#include <string>

namespace autochart {

// Syncs a folder as the mod syncs a headset, and prints what the mod would list. Links the folder to an account
// first if it is not linked.
void syncFolder(const std::string& site, const std::filesystem::path& headset, const SyncSettings& settings);

}
