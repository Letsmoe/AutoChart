#include "autochart/level_merge.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_archive.hpp"
#include "autochart/path_text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>

namespace autochart {
namespace {

using Json = nlohmann::ordered_json;

constexpr const char* infoFileName = "Info.dat";
constexpr const char* twoSabers = "Standard";
constexpr const char* stagesKey = "_environmentNames";
constexpr const char* stageIndexKey = "_environmentNameIdx";
constexpr const char* colorsKey = "_colorSchemes";
constexpr const char* colorsIndexKey = "_beatmapColorSchemeIdx";

constexpr double sameNumberTolerance = 1e-3;

// An Ogg page is at most this long and names in its header how many samples end with it.
constexpr std::streamoff maxPageBytes = 65'307;
constexpr std::size_t samplesPlace = 6;
constexpr std::size_t samplesBytes = 8;

UserError notMergeable() {
    return UserError("The levels of a song could not be put together");
}

Json readInfo(const std::filesystem::path& folder) {
    std::ifstream file(folder / infoFileName, std::ios::binary);
    return Json::parse(file);
}

// 0 if the file does not end like an Ogg file.
std::uint64_t songSamples(const std::filesystem::path& song) {
    std::ifstream file(song, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size <= 0) {
        return 0;
    }
    file.seekg(std::max<std::streamoff>(size - maxPageBytes, 0));
    const std::string end{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const std::size_t page = end.rfind("OggS");
    if (page == std::string::npos || page + samplesPlace + samplesBytes > end.size()) {
        return 0;
    }
    std::uint64_t samples = 0;
    for (std::size_t index = 0; index < samplesBytes; index++) {
        const auto digit = static_cast<unsigned char>(end[page + samplesPlace + index]);
        samples |= static_cast<std::uint64_t>(digit) << (8 * index);
    }
    return samples;
}

// The charts for two sabers; added to the level if there are none.
Json& chartsOf(Json& info) {
    Json& sets = info.at("_difficultyBeatmapSets");
    for (Json& set : sets) {
        if (set.at("_beatmapCharacteristicName") == twoSabers) {
            return set.at("_difficultyBeatmaps");
        }
    }
    sets.push_back(Json{{"_beatmapCharacteristicName", twoSabers}, {"_difficultyBeatmaps", Json::array()}});
    return sets.back().at("_difficultyBeatmaps");
}

MergeableLevel readMergeable(const std::filesystem::path& folder) {
    Json info = readInfo(folder);
    // Charts name their stage and colours by the place in these lists.
    if (info.at(stagesKey).empty() || info.at(colorsKey).empty()) {
        throw notMergeable();
    }
    MergeableLevel level{
        .songName = info.at("_songName").get<std::string>(),
        .songAuthorName = info.at("_songAuthorName").get<std::string>(),
        .beatsPerMinute = info.at("_beatsPerMinute").get<double>(),
        .songTimeOffset = info.at("_songTimeOffset").get<double>(),
        .songSamples = songSamples(folder / utf8Path(info.at("_songFilename").get<std::string>())),
        .difficulties = {},
    };
    for (const Json& chart : chartsOf(info)) {
        level.difficulties.insert(chart.at("_difficulty").get<std::string>());
    }
    return level;
}

bool isSameNumber(double first, double second) {
    return std::abs(first - second) < sameNumberTolerance;
}

// Where the list has the entry, which is added if it is missing.
std::size_t placeIn(Json& list, const Json& entry) {
    const auto found = std::find(list.begin(), list.end(), entry);
    if (found != list.end()) {
        return static_cast<std::size_t>(found - list.begin());
    }
    list.push_back(entry);
    return list.size() - 1;
}

// Lets the chart name the same entry in the other level's list.
void moveEntry(Json& chart, const char* indexKey, const Json& from, Json& to) {
    chart[indexKey] = placeIn(to, from.at(chart.at(indexKey).get<std::size_t>()));
}

void copyChart(const std::string& fileName, const std::filesystem::path& folder, const std::filesystem::path& destination) {
    const std::filesystem::path file = utf8Path(fileName);
    if (file != file.filename() || std::filesystem::exists(destination / file)) {
        throw notMergeable();
    }
    std::filesystem::copy_file(folder / file, destination / file);
}

void addCharts(Json& merged, const std::filesystem::path& folder, const std::filesystem::path& destination) {
    Json info = readInfo(folder);
    for (Json chart : chartsOf(info)) {
        moveEntry(chart, stageIndexKey, info.at(stagesKey), merged.at(stagesKey));
        moveEntry(chart, colorsIndexKey, info.at(colorsKey), merged.at(colorsKey));
        copyChart(chart.at("_beatmapFilename").get<std::string>(), folder, destination);
        chartsOf(merged).push_back(std::move(chart));
    }
}

void sortByDifficulty(Json& charts) {
    std::stable_sort(charts.begin(), charts.end(), [](const Json& first, const Json& second) {
        return first.at("_difficultyRank").get<int>() < second.at("_difficultyRank").get<int>();
    });
}

void writeInfo(const std::filesystem::path& folder, const Json& info) {
    std::ofstream file(folder / infoFileName, std::ios::binary);
    file << info.dump(-1, ' ', false, Json::error_handler_t::replace);
    file.close();
    if (!file) {
        throw UserError("Could not save it. Is the storage full?");
    }
}

}

std::optional<MergeableLevel> mergeableLevel(const std::filesystem::path& folder) {
    try {
        return readMergeable(folder);
    } catch (const Json::exception&) {
        return std::nullopt;
    } catch (const UserError&) {
        return std::nullopt;
    }
}

bool canMerge(const MergeableLevel& first, const MergeableLevel& second) {
    const bool isSameSong = first.songName == second.songName && first.songAuthorName == second.songAuthorName &&
                            first.songSamples == second.songSamples && isSameNumber(first.beatsPerMinute, second.beatsPerMinute) &&
                            isSameNumber(first.songTimeOffset, second.songTimeOffset);
    return isSameSong && std::ranges::none_of(first.difficulties,
                                              [&](const std::string& difficulty) { return second.difficulties.contains(difficulty); });
}

void mergeLevels(const std::vector<std::filesystem::path>& folders, const std::filesystem::path& destination) {
    std::filesystem::remove_all(destination);
    std::filesystem::create_directories(destination);
    for (const std::filesystem::path& file : levelFiles(folders.front())) {
        std::filesystem::copy_file(file, destination / file.filename());
    }
    try {
        Json merged = readInfo(folders.front());
        for (std::size_t index = 1; index < folders.size(); index++) {
            addCharts(merged, folders[index], destination);
        }
        sortByDifficulty(chartsOf(merged));
        writeInfo(destination, merged);
    } catch (const Json::exception&) {
        throw notMergeable();
    }
}

}
