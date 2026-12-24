#pragma once

#include <filesystem>

// The mod's own files live under its ModData folder; levels go where SongCore looks for them.
namespace autochart::paths {

inline const std::filesystem::path musicDirectory = "/sdcard/Music";
inline const std::filesystem::path dataDirectory = "/sdcard/ModData/com.beatgames.beatsaber/Mods/AutoChart";
inline const std::filesystem::path songDirectory = dataDirectory / "Songs";
inline const std::filesystem::path modelDirectory = dataDirectory / "model" / "beat-saber";
inline const std::filesystem::path temporaryDirectory = dataDirectory / "tmp";
// Covers of search results, emptied at every game start.
inline const std::filesystem::path onlineCoverDirectory = dataDirectory / "online-covers";
// Songs downloaded to be listened to, emptied at every game start.
inline const std::filesystem::path onlinePreviewDirectory = dataDirectory / "online-previews";
inline const std::filesystem::path importJournal = dataDirectory / "imports.txt";
inline const std::filesystem::path difficultySetting = dataDirectory / "difficulty.txt";
// Names what is switched off.
inline const std::filesystem::path withoutSetting = dataDirectory / "without.txt";
// Empty while every song gets the stage that fits it.
inline const std::filesystem::path stageSetting = dataDirectory / "stage.txt";
// For songs without a cover of their own.
inline const std::filesystem::path defaultCover = dataDirectory / "cover.png";

// Only the running job may use it.
inline std::filesystem::path emptyTemporaryDirectory() {
    std::filesystem::remove_all(temporaryDirectory);
    std::filesystem::create_directories(temporaryDirectory);
    return temporaryDirectory;
}

}
