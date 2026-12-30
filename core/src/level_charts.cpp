#include "autochart/level_charts.hpp"

#include "level_files.hpp"

#include <algorithm>
#include <optional>
#include <string>

namespace autochart {
namespace {

using Json = nlohmann::json;

// What the two formats of Info.dat say about a difficulty.
struct ListedChart {
    std::string difficulty;
    std::string file;
    Json customData;
};

Json entryOf(const Json& object, const char* name) {
    if (!object.is_object() || !object.contains(name)) {
        return {};
    }
    return object.at(name);
}

std::string textOf(const Json& object, const char* name) {
    const Json entry = entryOf(object, name);
    if (!entry.is_string()) {
        return "";
    }
    return entry.get<std::string>();
}

void addSetCharts(const Json& set, std::vector<ListedChart>& charts) {
    if (textOf(set, "_beatmapCharacteristicName") != "Standard") {
        return;
    }
    for (const Json& beatmap : entryOf(set, "_difficultyBeatmaps")) {
        charts.push_back({textOf(beatmap, "_difficulty"), textOf(beatmap, "_beatmapFilename"), entryOf(beatmap, "_customData")});
    }
}

// Some levels name it in lower case.
Json readInfo(const std::filesystem::path& folder) {
    const Json info = readJsonFile(folder / "Info.dat");
    if (!info.is_null()) {
        return info;
    }
    return readJsonFile(folder / "info.dat");
}

std::vector<ListedChart> listedCharts(const Json& info) {
    std::vector<ListedChart> charts;
    for (const Json& set : entryOf(info, "_difficultyBeatmapSets")) {
        addSetCharts(set, charts);
    }
    for (const Json& beatmap : entryOf(info, "difficultyBeatmaps")) {
        if (textOf(beatmap, "characteristic") == "Standard") {
            charts.push_back({textOf(beatmap, "difficulty"), textOf(beatmap, "beatmapDataFilename"), entryOf(beatmap, "customData")});
        }
    }
    return charts;
}

std::string songFileName(const Json& info) {
    const std::string name = textOf(info, "_songFilename");
    if (!name.empty()) {
        return name;
    }
    return textOf(entryOf(info, "audio"), "songFilename");
}

bool requiresMods(const Json& customData) {
    return !entryOf(customData, "_requirements").empty() || !entryOf(customData, "requirements").empty();
}

// Version 2 counts bombs among its notes.
bool isColorNote(const Json& note) {
    const Json type = entryOf(note, "_type");
    return type == 0 || type == 1;
}

// Empty for a file that holds no beatmap.
std::optional<int> noteCountOf(const std::filesystem::path& file) {
    const Json beatmap = readJsonFile(file);
    const Json colorNotes = entryOf(beatmap, "colorNotes");
    if (colorNotes.is_array()) {
        return static_cast<int>(colorNotes.size());
    }
    const Json notes = entryOf(beatmap, "_notes");
    if (notes.is_array()) {
        return static_cast<int>(std::ranges::count_if(notes, isColorNote));
    }
    return std::nullopt;
}

void addChart(const std::filesystem::path& folder, const ListedChart& listed, std::vector<LevelChart>& charts) {
    const auto difficulty =
        std::ranges::find_if(allDifficulties, [&](Difficulty candidate) { return difficultyName(candidate) == listed.difficulty; });
    if (difficulty == allDifficulties.end() || requiresMods(listed.customData)) {
        return;
    }
    if (const std::optional<int> noteCount = noteCountOf(fileIn(folder, listed.file))) {
        charts.push_back({*difficulty, *noteCount});
    }
}

// Those of the level whose song is there.
std::vector<ListedChart> playableCharts(const std::filesystem::path& folder) {
    const Json info = readInfo(folder);
    if (fileIn(folder, songFileName(info)).empty()) {
        return {};
    }
    return listedCharts(info);
}

}

std::vector<LevelChart> readLevelCharts(const std::filesystem::path& folder) {
    std::vector<LevelChart> charts;
    for (const ListedChart& listed : playableCharts(folder)) {
        addChart(folder, listed, charts);
    }
    std::ranges::sort(charts, {}, &LevelChart::difficulty);
    return charts;
}

// Reads only this difficulty's file.
bool canStartChart(const std::filesystem::path& folder, Difficulty difficulty) {
    std::vector<ListedChart> listed = playableCharts(folder);
    std::erase_if(listed, [&](const ListedChart& chart) { return chart.difficulty != difficultyName(difficulty); });
    std::vector<LevelChart> charts;
    for (const ListedChart& chart : listed) {
        addChart(folder, chart, charts);
    }
    return !charts.empty();
}

std::filesystem::path levelCoverFile(const std::filesystem::path& folder) {
    const Json info = readInfo(folder);
    const std::string name = textOf(info, "_coverImageFilename");
    if (!name.empty()) {
        return fileIn(folder, name);
    }
    return fileIn(folder, textOf(info, "coverImageFilename"));
}

}
