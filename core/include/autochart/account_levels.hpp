#pragma once

#include "autochart/chart.hpp"

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace autochart {

// A folder that holds a level, or some difficulties of one.
struct LevelPart {
    // Among the levels.
    std::string folder;
    // Of the folder's content when the headset and the account last agreed. Empty if they never did.
    std::string hash;

    bool operator==(const LevelPart&) const = default;
};

// A level that the headset shares with an account.
struct SyncedLevel {
    // In the account. Empty for a level that has to be saved as a new one.
    std::string id;
    // The account's revision that the headset has; 0 until the site confirmed one.
    int revision = 0;
    // The mod generates one difficulty at a time, each into a folder of its own; in the account they are one level.
    // Empty while the account's level is not installed.
    std::vector<LevelPart> parts;
    // Whether parts of other levels were sent as a part of this one, and no answer came.
    bool isMerging = false;
    // The id of the level that holds all of this one, which can be removed from the account.
    std::string mergedInto;
    // Of content that the site does not take.
    std::string refusedHash;
    // How many levels the account had when it took no more; 0 if it did not say so.
    int accountSizeWhenFull = 0;
    std::string songName;
    std::string songAuthorName;
};

// Each account has a journal of its own.
std::filesystem::path levelJournalFile(const std::filesystem::path& journalDirectory, const std::string& accountId);
std::vector<SyncedLevel> readLevelJournal(const std::filesystem::path& file);
void writeLevelJournal(const std::filesystem::path& file, const std::vector<SyncedLevel>& levels);

// A level that came from an account, as the mod lists it.
struct AccountLevel {
    std::filesystem::path folder;
    std::string songName;
    std::string songAuthorName;
    std::filesystem::path song;
    // Empty without one.
    std::filesystem::path cover;
    // Those for two sabers, easiest first. Empty if the level was deleted on the headset.
    std::vector<Difficulty> difficulties;

    bool isPresent() const {
        return !difficulties.empty();
    }
};

// The levels of all journals, without the ones the mod generated itself.
std::vector<AccountLevel> accountLevels(const std::filesystem::path& journalDirectory, const std::filesystem::path& levelsRoot,
                                        const std::set<std::string>& generatedNames);

// Whether the level was made for the song, going by their names.
bool isLevelOfSong(const AccountLevel& level, const std::filesystem::path& song);

// The hardest one that is not harder than wanted, else the easiest. Wanted if there is none.
Difficulty closestDifficulty(const std::vector<Difficulty>& difficulties, Difficulty wanted);

}
