#pragma once

#include "autochart/account_levels.hpp"
#include "autochart/song_library.hpp"

#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace autochart {

enum class ImportState {
    Waiting,
    Importing,
    Ready,
    // The player deleted the level; it is not made again on its own.
    Removed,
    Failed,
};

struct ImportEntry {
    std::filesystem::path song;
    ImportState state = ImportState::Waiting;
    // Why the import failed.
    std::string failure;
    // The level from the account that stands for the generated one. For a level without a song file on the
    // headset, `song` is the level's own.
    std::optional<AccountLevel> accountLevel;
};

// Whether the entry is a level from the account without a song file on the headset.
bool isAccountOnly(const ImportEntry& entry);
SongTitle entryTitle(const ImportEntry& entry);
// The names of the levels that the journal of a queue says were generated.
std::set<std::string> importedLevelNames(const std::filesystem::path& journalFile);

// Decides which song becomes a level next. The settings are the same for all songs. A journal file remembers
// across game starts which levels were made and which ones the game did not survive. Not thread-safe.
class ImportQueue {
public:
    ImportQueue(std::filesystem::path levelsRoot, std::filesystem::path journalFile, const LevelSettings& settings);

    // Takes effect with the next setSongs. A song with a level from the account gets none of its own.
    void setAccountLevels(std::vector<AccountLevel> levels) {
        accountLevels = std::move(levels);
    }
    // Replaces the songs. Failures and the running import are kept.
    void setSongs(const std::vector<std::filesystem::path>& songs);
    // Levels with other settings are kept, but no longer count. Must not be called during an import.
    void setSettings(const LevelSettings& settings);
    const LevelSettings& settings() const {
        return levelSettings;
    }
    const std::vector<ImportEntry>& entries() const {
        return songEntries;
    }
    std::filesystem::path levelFolder(const std::filesystem::path& song) const;

    // The requested song, else the first one that waits.
    std::optional<std::filesystem::path> next() const;
    // Puts a song first, also one that failed or was removed.
    void request(const std::filesystem::path& song);
    bool isRequested(const std::filesystem::path& song) const {
        return song == requestedSong;
    }

    void started(const std::filesystem::path& song);
    void succeeded(const std::filesystem::path& song);
    // Stopped for now; the song waits again.
    void interrupted(const std::filesystem::path& song);
    void failed(const std::filesystem::path& song, const std::string& reason);

private:
    const ImportEntry* find(const std::filesystem::path& song) const;
    void replaceEntries(std::vector<ImportEntry> entries);
    ImportEntry entryFor(const std::filesystem::path& song);
    // Returns which levels stand for one of the entries now.
    std::vector<bool> claimAccountLevels(std::vector<ImportEntry>& entries) const;
    void claimAccountLevel(ImportEntry& entry, std::vector<bool>& isClaimed) const;
    void markDeletedAccountLevel(ImportEntry& entry) const;
    void forgetRequest(const std::filesystem::path& song);
    void setState(const std::filesystem::path& song, ImportState state, const std::string& failure = "");
    void readJournal();
    void applyJournalEntry(const std::string& event, const std::string& levelName);
    void record(const std::string& event, const std::filesystem::path& song);

    std::filesystem::path levelsRoot;
    std::filesystem::path journalFile;
    LevelSettings levelSettings;
    std::vector<ImportEntry> songEntries;
    // Where each song is among the entries.
    std::map<std::filesystem::path, std::size_t> entryPositions;
    std::vector<std::filesystem::path> songFiles;
    std::vector<AccountLevel> accountLevels;
    std::filesystem::path requestedSong;
    std::set<std::string> importedLevels;
    // Starts since the last one that ended with the game still running.
    std::map<std::string, int> unfinishedStarts;
};

}
