#pragma once

#include <filesystem>
#include <vector>

// The mod's own files live under its ModData folder; levels go where SongCore looks for them.
namespace autochart::paths {

inline const std::filesystem::path musicDirectory = "/sdcard/Music";
// The data of all mods, and the mods themselves.
inline const std::filesystem::path modDataDirectory = "/sdcard/ModData/com.beatgames.beatsaber";
// Where ModsBeforeFriday keeps its copies, in a folder for each version of the game.
inline const std::filesystem::path packageDirectory = modDataDirectory / "Packages";
inline const std::filesystem::path dataDirectory = modDataDirectory / "Mods" / "AutoChart";
// Holds the files of a new version while it is installed.
inline const std::filesystem::path updateDirectory = dataDirectory / "update";
inline const std::filesystem::path songDirectory = dataDirectory / "Songs";
inline const std::filesystem::path modelDirectory = dataDirectory / "model" / "beat-saber";
inline const std::filesystem::path temporaryDirectory = dataDirectory / "tmp";
// The songs' covers, scaled for the game.
inline const std::filesystem::path coverDirectory = dataDirectory / "covers";
// Those of the levels that others made.
inline const std::filesystem::path installedCoverDirectory = dataDirectory / "installed-covers";
// Only the game can read it.
inline const std::filesystem::path privateDirectory = "/data/data/com.beatgames.beatsaber/files/AutoChart";

// What belongs to the account on the site, or came from the site. A build against another site keeps its own, so
// that it never changes or sends what belongs to the real one.
#ifdef AUTOCHART_SITE_ADDRESS
inline const std::filesystem::path siteDirectory = dataDirectory / "Test";
inline const std::filesystem::path privateSiteDirectory = privateDirectory / "Test";
#else
inline const std::filesystem::path siteDirectory = dataDirectory;
inline const std::filesystem::path privateSiteDirectory = privateDirectory;
#endif

// Where the account's songs are downloaded to.
inline const std::filesystem::path accountSongDirectory = siteDirectory / "Songs";
// The covers of the site's levels, for one start of the game.
inline const std::filesystem::path communityCoverDirectory = siteDirectory / "community-covers";
// The letters that stand for players.
inline const std::filesystem::path playerPictureDirectory = dataDirectory / "player-pictures";
// Holds the files of the level that is being downloaded.
inline const std::filesystem::path downloadDirectory = siteDirectory / "download";
// The downloaded sabers and the choice of one.
inline const std::filesystem::path saberDirectory = siteDirectory / "sabers";
// Sabers of the site that the player only looked at, for one start of the game.
inline const std::filesystem::path viewedSaberDirectory = siteDirectory / "viewed-sabers";
// The generated levels that the account takes over; none of the real ones for another site.
inline const std::filesystem::path uploadedImportJournal = siteDirectory / "imports.txt";
inline const std::filesystem::path importJournal = dataDirectory / "imports.txt";
inline const std::filesystem::path difficultySetting = dataDirectory / "difficulty.txt";
// The notes per second; empty while the difficulty decides.
inline const std::filesystem::path densitySetting = dataDirectory / "density.txt";
// Names what is switched off.
inline const std::filesystem::path withoutSetting = dataDirectory / "without.txt";
// Empty while every song gets the stage that fits it.
inline const std::filesystem::path stageSetting = dataDirectory / "stage.txt";
// The switches for one hand, sitting and not crouching.
inline const std::filesystem::path accessibilitySetting = dataDirectory / "accessibility.txt";
inline const std::filesystem::path syncSetting = siteDirectory / "sync.txt";
// Names the side the ghost of a race stands on.
// Names the dare that was sent to the headset and shown last.
inline const std::filesystem::path shownDare = siteDirectory / "shown-dare.txt";
// Holds the files of the account's level that is being installed. The levels' journals lie beside it.
inline const std::filesystem::path syncedLevelDirectory = siteDirectory / "synced-level";
// Which songs went between the headset and the account.
inline const std::filesystem::path syncJournal = siteDirectory / "synced.txt";
// Holds the key to the account's songs, so it lies where other apps cannot read it.
inline const std::filesystem::path accountFile = privateSiteDirectory / "account.txt";
// Which version of the site's levels each folder holds.
inline const std::filesystem::path communityVersions = siteDirectory / "community-versions.txt";
// Finished plays for the leaderboards. They show the player's movements, so they lie where other apps cannot read them.
inline const std::filesystem::path waitingPlayDirectory = accountFile.parent_path() / "plays";
// Exists while the player takes part in the leaderboards.
inline const std::filesystem::path leaderboardConsent = accountFile.parent_path() / "leaderboards.txt";
// For songs without a cover of their own.
inline const std::filesystem::path defaultCover = dataDirectory / "cover.png";

// Every folder with songs on the headset.
inline std::vector<std::filesystem::path> songFolders() {
    std::vector<std::filesystem::path> folders{songDirectory, musicDirectory};
    if (accountSongDirectory != songDirectory) {
        folders.push_back(accountSongDirectory);
    }
    return folders;
}

// Only the running job may use it.
inline std::filesystem::path emptyTemporaryDirectory() {
    std::filesystem::remove_all(temporaryDirectory);
    std::filesystem::create_directories(temporaryDirectory);
    return temporaryDirectory;
}

}
