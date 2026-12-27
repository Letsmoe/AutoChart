#pragma once

#include <filesystem>

// The mod's own files live under its ModData folder; levels go where SongCore looks for them.
namespace autochart::paths {

inline const std::filesystem::path musicDirectory = "/sdcard/Music";
inline const std::filesystem::path dataDirectory = "/sdcard/ModData/com.beatgames.beatsaber/Mods/AutoChart";
inline const std::filesystem::path songDirectory = dataDirectory / "Songs";
inline const std::filesystem::path modelDirectory = dataDirectory / "model" / "beat-saber";
inline const std::filesystem::path temporaryDirectory = dataDirectory / "tmp";
// The songs' covers, scaled for the game.
inline const std::filesystem::path coverDirectory = dataDirectory / "covers";
// The covers of the site's levels, for one start of the game.
inline const std::filesystem::path communityCoverDirectory = dataDirectory / "community-covers";
// Holds the files of the level that is being downloaded.
inline const std::filesystem::path downloadDirectory = dataDirectory / "download";
// The downloaded sabers and the choice of one.
inline const std::filesystem::path saberDirectory = dataDirectory / "sabers";
// Sabers of the site that the player only looked at, for one start of the game.
inline const std::filesystem::path viewedSaberDirectory = dataDirectory / "viewed-sabers";
inline const std::filesystem::path importJournal = dataDirectory / "imports.txt";
inline const std::filesystem::path difficultySetting = dataDirectory / "difficulty.txt";
// Names what is switched off.
inline const std::filesystem::path withoutSetting = dataDirectory / "without.txt";
// Empty while every song gets the stage that fits it.
inline const std::filesystem::path stageSetting = dataDirectory / "stage.txt";
inline const std::filesystem::path syncSetting = dataDirectory / "sync.txt";
// Holds the files of the account's level that is being installed. The levels' journals lie beside it.
inline const std::filesystem::path syncedLevelDirectory = dataDirectory / "synced-level";
// Which songs went between the headset and the account.
inline const std::filesystem::path syncJournal = dataDirectory / "synced.txt";
// Holds the key to the account's songs, so it lies where other apps cannot read it.
inline const std::filesystem::path accountFile = "/data/data/com.beatgames.beatsaber/files/AutoChart/account.txt";
// Which version of the site's levels each folder holds.
inline const std::filesystem::path communityVersions = dataDirectory / "community-versions.txt";
// Finished plays for the leaderboards. They show the player's movements, so they lie where other apps cannot read them.
inline const std::filesystem::path waitingPlayDirectory = accountFile.parent_path() / "plays";
// Exists while the player takes part in the leaderboards.
inline const std::filesystem::path leaderboardConsent = accountFile.parent_path() / "leaderboards.txt";
// For songs without a cover of their own.
inline const std::filesystem::path defaultCover = dataDirectory / "cover.png";

// Only the running job may use it.
inline std::filesystem::path emptyTemporaryDirectory() {
    std::filesystem::remove_all(temporaryDirectory);
    std::filesystem::create_directories(temporaryDirectory);
    return temporaryDirectory;
}

}
