#include "autochart/import_queue.hpp"

#include "autochart/path_text.hpp"

#include <algorithm>
#include <fstream>

namespace autochart {
namespace {

// Closing the game during an import is normal once; a song that crashes the game does it every time.
constexpr int maxUnfinishedStarts = 2;

bool needsLevel(const ImportEntry& entry) {
    return entry.state != ImportState::Ready && entry.state != ImportState::Importing;
}

}

bool isAccountOnly(const ImportEntry& entry) {
    return entry.accountLevel && entry.accountLevel->song == entry.song;
}

SongTitle entryTitle(const ImportEntry& entry) {
    if (isAccountOnly(entry)) {
        return SongTitle{entry.accountLevel->songName, entry.accountLevel->songAuthorName};
    }
    return songTitle(entry.song);
}

std::set<std::string> importedLevelNames(const std::filesystem::path& journalFile) {
    std::set<std::string> names;
    std::ifstream file(journalFile);
    const std::string imported = "imported ";
    for (std::string line; std::getline(file, line);) {
        if (line.starts_with(imported)) {
            names.insert(line.substr(imported.size()));
        }
    }
    return names;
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
    // Failures belong to the levels with the other settings.
    replaceEntries({});
    setSongs(std::vector(songFiles));
}

void ImportQueue::setSongs(const std::vector<std::filesystem::path>& songs) {
    std::vector<ImportEntry> updated;
    for (const std::filesystem::path& song : songs) {
        updated.push_back(entryFor(song));
    }
    const std::vector<bool> isClaimed = claimAccountLevels(updated);
    for (std::size_t index = 0; index < accountLevels.size(); index++) {
        const AccountLevel& level = accountLevels[index];
        if (level.isPresent() && !isClaimed[index]) {
            updated.push_back({level.song, ImportState::Ready, "", level});
        }
    }
    songFiles = songs;
    replaceEntries(std::move(updated));
}

std::vector<bool> ImportQueue::claimAccountLevels(std::vector<ImportEntry>& entries) const {
    std::vector<bool> isClaimed(accountLevels.size(), false);
    for (ImportEntry& entry : entries) {
        claimAccountLevel(entry, isClaimed);
        markDeletedAccountLevel(entry);
    }
    return isClaimed;
}

void ImportQueue::claimAccountLevel(ImportEntry& entry, std::vector<bool>& isClaimed) const {
    if (!needsLevel(entry)) {
        return;
    }
    for (std::size_t index = 0; index < accountLevels.size(); index++) {
        const AccountLevel& level = accountLevels[index];
        if (level.isPresent() && !isClaimed[index] && isLevelOfSong(level, entry.song)) {
            entry = {entry.song, ImportState::Ready, "", level};
            isClaimed[index] = true;
            return;
        }
    }
}

// A level the player deleted is not made again on its own.
void ImportQueue::markDeletedAccountLevel(ImportEntry& entry) const {
    if (entry.state != ImportState::Waiting || entry.song == requestedSong) {
        return;
    }
    const bool isDeleted = std::ranges::any_of(
        accountLevels, [&](const AccountLevel& level) { return !level.isPresent() && isLevelOfSong(level, entry.song); });
    if (isDeleted) {
        entry.state = ImportState::Removed;
    }
}

std::filesystem::path ImportQueue::levelFolder(const std::filesystem::path& song) const {
    const ImportEntry* entry = find(song);
    if (entry && entry->accountLevel) {
        return entry->accountLevel->folder;
    }
    return levelsRoot / utf8Path(levelFolderName(song, levelSettings));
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
    forgetRequest(song);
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
    forgetRequest(song);
    setState(song, ImportState::Failed, reason);
}

// A request is for one level, not for those with other settings.
void ImportQueue::forgetRequest(const std::filesystem::path& song) {
    if (song == requestedSong) {
        requestedSong.clear();
    }
}

const ImportEntry* ImportQueue::find(const std::filesystem::path& song) const {
    const auto position = entryPositions.find(song);
    if (position == entryPositions.end()) {
        return nullptr;
    }
    return &songEntries[position->second];
}

void ImportQueue::replaceEntries(std::vector<ImportEntry> entries) {
    songEntries = std::move(entries);
    entryPositions.clear();
    for (std::size_t position = 0; position < songEntries.size(); position++) {
        entryPositions.emplace(songEntries[position].song, position);
    }
}

ImportEntry ImportQueue::entryFor(const std::filesystem::path& song) {
    const std::string levelName = levelFolderName(song, levelSettings);
    const ImportEntry* known = find(song);
    if (known && known->state == ImportState::Importing) {
        return *known;
    }
    std::error_code failure;
    if (std::filesystem::exists(levelsRoot / utf8Path(levelName) / "Info.dat", failure)) {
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
    const auto position = entryPositions.find(song);
    if (position == entryPositions.end()) {
        return;
    }
    ImportEntry& entry = songEntries[position->second];
    entry.state = state;
    entry.failure = failure;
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
