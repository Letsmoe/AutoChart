#include "autochart/chart_seed.hpp"

#include "autochart/path_text.hpp"
#include "autochart/song_library.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <optional>
#include <random>
#include <string>
#include <string_view>

namespace autochart {
namespace {

// Whether the folder's name differs from the plain level's only by what levelFolderName and publishLevel append.
bool isVariant(const std::string& folderName, const std::string& plainName) {
    if (!folderName.starts_with(plainName)) {
        return false;
    }
    const std::string_view rest = std::string_view(folderName).substr(plainName.size());
    constexpr std::array<std::string_view, 3> additions{" without ", " on ", " ("};
    return rest.empty() || std::ranges::any_of(additions, [&](std::string_view addition) { return rest.starts_with(addition); });
}

// Nothing for levels that do not name their seed.
std::optional<unsigned> seedOf(const std::filesystem::path& infoFile) {
    std::ifstream file(infoFile);
    const nlohmann::json info = nlohmann::json::parse(file, nullptr, false);
    const nlohmann::json::json_pointer place("/_customData/_autoChartSeed");
    if (info.is_discarded() || !info.contains(place) || !info.at(place).is_number_unsigned()) {
        return std::nullopt;
    }
    return info.at(place).get<unsigned>();
}

}

unsigned randomSeed() {
    return std::random_device{}();
}

unsigned seedLike(const std::filesystem::path& levelsRoot, const std::filesystem::path& song, const LevelSettings& settings) {
    const std::string plainName = levelFolderName(
        song, LevelSettings{.difficulty = settings.difficulty, .instantsPerSecond = settings.instantsPerSecond, .extras = {}, .stage = {}});
    std::optional<unsigned> newest;
    std::filesystem::file_time_type newestTime = std::filesystem::file_time_type::min();
    std::error_code failure;
    for (const auto& entry : std::filesystem::directory_iterator(levelsRoot, failure)) {
        if (!isVariant(utf8Text(entry.path().filename()), plainName)) {
            continue;
        }
        const std::filesystem::path infoFile = entry.path() / "Info.dat";
        const std::optional<unsigned> seed = seedOf(infoFile);
        const std::filesystem::file_time_type time = std::filesystem::last_write_time(infoFile, failure);
        if (seed && time >= newestTime) {
            newest = seed;
            newestTime = time;
        }
    }
    if (!newest) {
        return randomSeed();
    }
    return *newest;
}

}
