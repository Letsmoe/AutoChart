#pragma once

#include "autochart/chart.hpp"
#include "autochart/extras.hpp"
#include "autochart/light_show.hpp"
#include "autochart/stage.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

struct SongTitle {
    std::string title;
    // Empty when the file name does not hold one.
    std::string artist;
};

// File names follow "Artist - Title".
SongTitle songTitle(const std::filesystem::path& song);
SongTitle splitSongName(const std::string& name);

// All audio files below the folders, sorted by file name. Folders that do not exist are skipped.
std::vector<std::filesystem::path> findSongs(const std::vector<std::filesystem::path>& folders);

// An image beside the song with the same name.
std::optional<std::filesystem::path> findSidecarCover(const std::filesystem::path& song);

// Whether the file name holds every word of the query, in any order and letter case.
bool matchesSearch(const std::filesystem::path& song, const std::string& query);

// How many words of the query the text does not hold, in any letter case.
int missingWords(const std::string& text, const std::string& query);

// What a level is made with, besides its song.
struct LevelSettings {
    Difficulty difficulty = Difficulty::Normal;
    // The difficulty's own if none is chosen.
    std::optional<double> instantsPerSecond;
    ExtraSwitches extras;
    // Every song's own fitting one if none is chosen.
    std::optional<Stage> stage;

    bool operator==(const LevelSettings&) const = default;
};

// The folder name of the song's level, the same every time.
std::string levelFolderName(const std::filesystem::path& song, const LevelSettings& settings);

}
