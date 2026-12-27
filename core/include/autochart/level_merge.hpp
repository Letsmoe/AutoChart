#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace autochart {

// What decides whether two levels can become one.
struct MergeableLevel {
    std::string songName;
    std::string songAuthorName;
    double beatsPerMinute = 0;
    double songTimeOffset = 0;
    // The length of the song.
    std::uint64_t songSamples = 0;
    // Those for two sabers.
    std::set<std::string> difficulties;
};

// Empty for a level that is not laid out like the generated ones.
std::optional<MergeableLevel> mergeableLevel(const std::filesystem::path& folder);

// Whether both belong to the same recording and beat grid, and share no difficulty.
bool canMerge(const MergeableLevel& first, const MergeableLevel& second);

// Writes a level with everything of the first folder and the difficulties for two sabers of the others, each with
// its own stage and colours. The same folders always give the same files. Throws UserError.
void mergeLevels(const std::vector<std::filesystem::path>& folders, const std::filesystem::path& destination);

}
