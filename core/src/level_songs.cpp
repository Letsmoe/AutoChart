#include "autochart/level_songs.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/path_text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <fstream>
#include <set>

namespace autochart {
namespace {

using Json = nlohmann::json;

constexpr std::size_t maxSongNameBytes = 120;
constexpr const char* twoSabers = "Standard";

Json readInfo(const std::filesystem::path& folder) {
    std::ifstream file(folder / "Info.dat", std::ios::binary);
    return Json::parse(file);
}

// Empty for a name that leads out of the folder or to no file.
std::filesystem::path fileIn(const std::filesystem::path& folder, const std::string& name) {
    const std::filesystem::path file = utf8Path(name);
    std::error_code failure;
    if (name.empty() || file != file.filename() || !std::filesystem::is_regular_file(folder / file, failure)) {
        return {};
    }
    return folder / file;
}

std::vector<Difficulty> difficultiesNamed(const std::set<std::string>& names) {
    std::vector<Difficulty> difficulties;
    std::ranges::copy_if(allDifficulties, std::back_inserter(difficulties),
                         [&](Difficulty difficulty) { return names.contains(std::string(difficultyName(difficulty))); });
    return difficulties;
}

// Of a level in the form up to version 3.
LevelContent olderContent(const std::filesystem::path& folder, const Json& info) {
    std::set<std::string> names;
    for (const Json& set : info.value("_difficultyBeatmapSets", Json::array())) {
        if (set.value("_beatmapCharacteristicName", "") != twoSabers) {
            continue;
        }
        for (const Json& beatmap : set.value("_difficultyBeatmaps", Json::array())) {
            names.insert(beatmap.value("_difficulty", ""));
        }
    }
    return {.title = info.value("_songName", ""),
            .artist = info.value("_songAuthorName", ""),
            .song = fileIn(folder, info.value("_songFilename", "")),
            .cover = fileIn(folder, info.value("_coverImageFilename", "")),
            .difficulties = difficultiesNamed(names)};
}

LevelContent newerContent(const std::filesystem::path& folder, const Json& info) {
    std::set<std::string> names;
    for (const Json& beatmap : info.value("difficultyBeatmaps", Json::array())) {
        if (beatmap.value("characteristic", "") == twoSabers) {
            names.insert(beatmap.value("difficulty", ""));
        }
    }
    const Json song = info.value("song", Json::object());
    return {.title = song.value("title", ""),
            .artist = song.value("author", ""),
            .song = fileIn(folder, info.at("audio").value("songFilename", "")),
            .cover = fileIn(folder, info.value("coverImageFilename", "")),
            .difficulties = difficultiesNamed(names)};
}

std::string songName(const LevelContent& level) {
    if (level.artist.empty()) {
        return sanitizedFileName(level.title, maxSongNameBytes);
    }
    return sanitizedFileName(level.artist + " - " + level.title, maxSongNameBytes);
}

void copyOnce(const std::filesystem::path& source, const std::filesystem::path& destination) {
    std::error_code failure;
    std::filesystem::copy_file(source, destination, std::filesystem::copy_options::skip_existing, failure);
    if (failure) {
        throw UserError("The song could not be copied. The storage may be full.");
    }
}

}

LevelContent readLevelContent(const std::filesystem::path& levelFolder) {
    try {
        const Json info = readInfo(levelFolder);
        if (info.contains("audio")) {
            return newerContent(levelFolder, info);
        }
        return olderContent(levelFolder, info);
    } catch (const Json::exception&) {
        throw UserError("This level's Info.dat could not be read.");
    }
}

std::string existingDifficultiesText(const std::vector<Difficulty>& difficulties) {
    std::string text;
    for (Difficulty difficulty : difficulties) {
        if (text.empty()) {
            text = "This map has ";
        } else {
            text += ", ";
        }
        text += difficultyLabel(difficulty);
    }
    return text;
}

std::filesystem::path takeSong(const std::filesystem::path& levelFolder, const std::filesystem::path& songFolder) {
    const LevelContent level = readLevelContent(levelFolder);
    if (level.song.empty()) {
        throw UserError("This level has no song file.");
    }
    std::filesystem::create_directories(songFolder);
    const std::string name = songName(level);
    const std::filesystem::path copy = songFolder / utf8Path(name + ".egg");
    copyOnce(level.song, copy);
    if (!level.cover.empty()) {
        copyOnce(level.cover, songFolder / utf8Path(name + utf8Text(level.cover.extension())));
    }
    return copy;
}

}
