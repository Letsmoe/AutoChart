#pragma once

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
};

// Decides which song becomes a level next. The settings are the same for all songs. A journal file remembers
// across game starts which levels were made and which ones the game did not survive. Not thread-safe.
class ImportQueue {
public:
    ImportQueue(std::filesystem::path levelsRoot, std::filesystem::path journalFile, const LevelSettings& settings);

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
    ImportEntry* find(const std::filesystem::path& song);
    ImportEntry entryFor(const std::filesystem::path& song);
    void setState(const std::filesystem::path& song, ImportState state, const std::string& failure = "");
    void readJournal();
    void applyJournalEntry(const std::string& event, const std::string& levelName);
    void record(const std::string& event, const std::filesystem::path& song);

    std::filesystem::path levelsRoot;
    std::filesystem::path journalFile;
    LevelSettings levelSettings;
    std::vector<ImportEntry> songEntries;
    std::filesystem::path requestedSong;
    std::set<std::string> importedLevels;
    // Starts since the last one that ended with the game still running.
    std::map<std::string, int> unfinishedStarts;
};

}
