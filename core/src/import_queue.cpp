#include "autochart/import_queue.hpp"

#include <algorithm>
#include <fstream>

namespace autochart {
namespace {

// Closing the game during an import is normal once; a song that crashes the game does it every time.
constexpr int maxUnfinishedStarts = 2;

}

ImportQueue::ImportQueue(std::filesystem::path levelsRoot, std::filesystem::path journalFile, const LevelSettings& settings)
    : levelsRoot(std::move(levelsRoot)), journalFile(std::move(journalFile)), levelSettings(settings) {
    readJournal();
}

void ImportQueue::setSettings(const LevelSettings& settings) {
    if (settings == levelSettings) {
        return;
    }
    levelSettings = settings;
    std::vector<std::filesystem::path> songs;
    for (const ImportEntry& entry : songEntries) {
        songs.push_back(entry.song);
    }
    // Failures belong to the levels with the other settings.
    songEntries.clear();
    setSongs(songs);
}

void ImportQueue::setSongs(const std::vector<std::filesystem::path>& songs) {
    std::vector<ImportEntry> updated;
    for (const std::filesystem::path& song : songs) {
        updated.push_back(entryFor(song));
    }
    songEntries = std::move(updated);
}

std::filesystem::path ImportQueue::levelFolder(const std::filesystem::path& song) const {
    return levelsRoot / levelFolderName(song, levelSettings);
}

std::optional<std::filesystem::path> ImportQueue::next() const {
    std::optional<std::filesystem::path> first;
    for (const ImportEntry& entry : songEntries) {
        if (entry.state != ImportState::Waiting) {
            continue;
        }
        if (entry.song == requestedSong) {
            return entry.song;
        }
        if (!first) {
            first = entry.song;
        }
    }
    return first;
}

void ImportQueue::request(const std::filesystem::path& song) {
    const ImportEntry* entry = find(song);
    if (!entry || entry->state == ImportState::Importing || entry->state == ImportState::Ready) {
        return;
    }
    requestedSong = song;
    importedLevels.erase(levelFolderName(song, levelSettings));
    record("requested", song);
    setState(song, ImportState::Waiting);
}

void ImportQueue::started(const std::filesystem::path& song) {
    record("started", song);
    setState(song, ImportState::Importing);
}

void ImportQueue::succeeded(const std::filesystem::path& song) {
    record("imported", song);
    const std::string levelName = levelFolderName(song, levelSettings);
    importedLevels.insert(levelName);
    // The same song in two folders has one level.
    for (ImportEntry& entry : songEntries) {
        if (levelFolderName(entry.song, levelSettings) == levelName) {
            entry.state = ImportState::Ready;
            entry.failure.clear();
        }
    }
}

void ImportQueue::interrupted(const std::filesystem::path& song) {
    record("stopped", song);
    setState(song, ImportState::Waiting);
}

void ImportQueue::failed(const std::filesystem::path& song, const std::string& reason) {
    record("stopped", song);
    setState(song, ImportState::Failed, reason);
}

ImportEntry* ImportQueue::find(const std::filesystem::path& song) {
    const auto found = std::find_if(songEntries.begin(), songEntries.end(), [&](const ImportEntry& entry) { return entry.song == song; });
    if (found == songEntries.end()) {
        return nullptr;
    }
    return &*found;
}

ImportEntry ImportQueue::entryFor(const std::filesystem::path& song) {
    const std::string levelName = levelFolderName(song, levelSettings);
    const ImportEntry* known = find(song);
    if (known && known->state == ImportState::Importing) {
        return *known;
    }
    std::error_code failure;
    if (std::filesystem::exists(levelsRoot / levelName / "Info.dat", failure)) {
        return ImportEntry{song, ImportState::Ready, ""};
    }
    if (known && known->state == ImportState::Failed) {
        return *known;
    }
    if (importedLevels.contains(levelName)) {
        return ImportEntry{song, ImportState::Removed, ""};
    }
    const bool isRunning = std::any_of(songEntries.begin(), songEntries.end(), [&](const ImportEntry& entry) {
        return entry.state == ImportState::Importing && levelFolderName(entry.song, levelSettings) == levelName;
    });
    const auto starts = unfinishedStarts.find(levelName);
    if (!isRunning && starts != unfinishedStarts.end() && starts->second >= maxUnfinishedStarts) {
        return ImportEntry{song, ImportState::Failed, "The game closed twice while importing this song."};
    }
    return ImportEntry{song, ImportState::Waiting, ""};
}

void ImportQueue::setState(const std::filesystem::path& song, ImportState state, const std::string& failure) {
    ImportEntry* entry = find(song);
    if (!entry) {
        return;
    }
    entry->state = state;
    entry->failure = failure;
}

void ImportQueue::readJournal() {
    std::ifstream file(journalFile);
    std::string line;
    while (std::getline(file, line)) {
        const std::size_t separator = line.find(' ');
        if (separator != std::string::npos) {
            applyJournalEntry(line.substr(0, separator), line.substr(separator + 1));
        }
    }
}

void ImportQueue::applyJournalEntry(const std::string& event, const std::string& levelName) {
    if (event == "started") {
        unfinishedStarts[levelName]++;
        return;
    }
    unfinishedStarts.erase(levelName);
    if (event == "imported") {
        importedLevels.insert(levelName);
    }
    if (event == "requested") {
        importedLevels.erase(levelName);
    }
}

void ImportQueue::record(const std::string& event, const std::filesystem::path& song) {
    const std::string levelName = levelFolderName(song, levelSettings);
    applyJournalEntry(event, levelName);
    // Without the journal the queue still works for as long as the game runs.
    std::ofstream(journalFile, std::ios::app) << event << ' ' << levelName << '\n';
}

}
