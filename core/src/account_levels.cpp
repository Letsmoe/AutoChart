#include "autochart/account_levels.hpp"

#include "autochart/song_library.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>

namespace autochart {
namespace {

using Json = nlohmann::json;

constexpr const char* journalPrefix = "levels-";
constexpr const char* journalExtension = ".json";

bool isJournal(const std::filesystem::path& file) {
    return file.filename().string().starts_with(journalPrefix) && file.extension() == journalExtension;
}

// Null if the file is missing or holds no JSON.
Json readJsonFile(const std::filesystem::path& file) {
    std::ifstream content(file, std::ios::binary);
    if (!content) {
        return {};
    }
    const Json parsed = Json::parse(content, nullptr, false);
    if (parsed.is_discarded()) {
        return {};
    }
    return parsed;
}

LevelPart levelPart(const Json& entry) {
    return LevelPart{.folder = entry.value("folder", ""), .hash = entry.value("hash", "")};
}

// An entry without a list of parts names a single folder itself.
std::vector<LevelPart> levelParts(const Json& entry) {
    if (!entry.contains("parts") && !entry.value("folder", "").empty()) {
        return {levelPart(entry)};
    }
    std::vector<LevelPart> parts;
    std::ranges::transform(entry.value("parts", Json::array()), std::back_inserter(parts), levelPart);
    return parts;
}

SyncedLevel syncedLevel(const Json& entry) {
    return SyncedLevel{
        .id = entry.value("id", ""),
        .revision = entry.value("revision", 0),
        .parts = levelParts(entry),
        .isMerging = entry.value("isMerging", false),
        .mergedInto = entry.value("mergedInto", ""),
        .refusedHash = entry.value("refusedHash", ""),
        .accountSizeWhenFull = entry.value("accountSizeWhenFull", 0),
        .songName = entry.value("songName", ""),
        .songAuthorName = entry.value("songAuthorName", ""),
    };
}

Json journalEntry(const SyncedLevel& level) {
    Json parts = Json::array();
    for (const LevelPart& part : level.parts) {
        parts.push_back(Json{{"folder", part.folder}, {"hash", part.hash}});
    }
    return Json{
        {"id", level.id},
        {"revision", level.revision},
        {"parts", parts},
        {"isMerging", level.isMerging},
        {"mergedInto", level.mergedInto},
        {"refusedHash", level.refusedHash},
        {"accountSizeWhenFull", level.accountSizeWhenFull},
        {"songName", level.songName},
        {"songAuthorName", level.songAuthorName},
    };
}

void addDifficulty(const std::string& name, std::vector<Difficulty>& found) {
    std::ranges::copy_if(allDifficulties, std::back_inserter(found),
                         [&](Difficulty difficulty) { return difficultyName(difficulty) == name; });
}

std::vector<Difficulty> standardDifficulties(const Json& info) {
    std::vector<Difficulty> found;
    for (const Json& set : info.value("_difficultyBeatmapSets", Json::array())) {
        if (set.value("_beatmapCharacteristicName", "") != "Standard") {
            continue;
        }
        for (const Json& beatmap : set.value("_difficultyBeatmaps", Json::array())) {
            addDifficulty(beatmap.value("_difficulty", ""), found);
        }
    }
    std::ranges::sort(found);
    return found;
}

// A name from Info.dat must stay inside the level's folder.
std::filesystem::path fileIn(const std::filesystem::path& folder, const std::string& name) {
    if (name.empty() || name != std::filesystem::path(name).filename().string()) {
        return {};
    }
    std::error_code failure;
    if (!std::filesystem::is_regular_file(folder / name, failure)) {
        return {};
    }
    return folder / name;
}

AccountLevel accountLevel(const SyncedLevel& synced, const std::filesystem::path& folder) {
    AccountLevel level{.folder = folder,
                       .songName = synced.songName,
                       .songAuthorName = synced.songAuthorName,
                       .song = {},
                       .cover = {},
                       .difficulties = {}};
    const Json info = readJsonFile(folder / "Info.dat");
    if (!info.is_object()) {
        return level;
    }
    level.song = fileIn(folder, info.value("_songFilename", ""));
    level.cover = fileIn(folder, info.value("_coverImageFilename", ""));
    if (!level.song.empty()) {
        level.difficulties = standardDifficulties(info);
    }
    return level;
}

void addForeignParts(const SyncedLevel& synced, const std::filesystem::path& levelsRoot, const std::set<std::string>& generatedNames,
                     std::vector<AccountLevel>& levels) {
    for (const LevelPart& part : synced.parts) {
        const std::filesystem::path folder = levelsRoot / part.folder;
        const bool isListed = std::ranges::find(levels, folder, &AccountLevel::folder) != levels.end();
        if (!generatedNames.contains(part.folder) && !isListed) {
            levels.push_back(accountLevel(synced, folder));
        }
    }
}

void addAccountLevels(const std::filesystem::path& journal, const std::filesystem::path& levelsRoot,
                      const std::set<std::string>& generatedNames, std::vector<AccountLevel>& levels) {
    for (const SyncedLevel& synced : readLevelJournal(journal)) {
        addForeignParts(synced, levelsRoot, generatedNames, levels);
    }
}

// Letters and digits in lower case; other than ASCII characters stay as they are.
std::string plainName(const std::string& name) {
    std::string plain;
    for (unsigned char character : name) {
        if (std::isalnum(character) || character >= 0x80) {
            plain.push_back(static_cast<char>(std::tolower(character)));
        }
    }
    return plain;
}

bool isSameArtist(const std::string& artist, const std::string& author) {
    return artist.empty() || author.empty() || author == "unknown" || artist == author;
}

}

std::filesystem::path levelJournalFile(const std::filesystem::path& journalDirectory, const std::string& accountId) {
    return journalDirectory / (journalPrefix + accountId + journalExtension);
}

std::vector<SyncedLevel> readLevelJournal(const std::filesystem::path& file) {
    const Json journal = readJsonFile(file);
    std::vector<SyncedLevel> levels;
    if (!journal.is_object()) {
        return levels;
    }
    std::ranges::transform(journal.value("levels", Json::array()), std::back_inserter(levels), syncedLevel);
    return levels;
}

// Replaced as a whole, so that it is never read half written.
void writeLevelJournal(const std::filesystem::path& file, const std::vector<SyncedLevel>& levels) {
    Json entries = Json::array();
    std::ranges::transform(levels, std::back_inserter(entries), journalEntry);
    std::filesystem::create_directories(file.parent_path());
    std::filesystem::path unfinished = file;
    unfinished += ".new";
    std::ofstream(unfinished, std::ios::binary) << Json{{"levels", entries}}.dump(-1, ' ', false, Json::error_handler_t::replace);
    std::filesystem::rename(unfinished, file);
}

std::vector<AccountLevel> accountLevels(const std::filesystem::path& journalDirectory, const std::filesystem::path& levelsRoot,
                                        const std::set<std::string>& generatedNames) {
    std::vector<AccountLevel> levels;
    std::error_code failure;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(journalDirectory, failure)) {
        if (isJournal(entry.path())) {
            addAccountLevels(entry.path(), levelsRoot, generatedNames, levels);
        }
    }
    std::ranges::sort(levels, {}, &AccountLevel::folder);
    return levels;
}

bool isLevelOfSong(const AccountLevel& level, const std::filesystem::path& song) {
    const std::string name = plainName(level.songName);
    const std::string author = plainName(level.songAuthorName);
    const SongTitle title = songTitle(song);
    if (name.empty()) {
        return false;
    }
    if (plainName(title.title) == name && isSameArtist(plainName(title.artist), author)) {
        return true;
    }
    // Some level makers keep the whole file name as the song's name.
    const std::string stem = plainName(song.stem().string());
    return stem == name || stem == author + name;
}

Difficulty closestDifficulty(const std::vector<Difficulty>& difficulties, Difficulty wanted) {
    if (difficulties.empty()) {
        return wanted;
    }
    const auto harder = std::ranges::upper_bound(difficulties, wanted);
    if (harder == difficulties.begin()) {
        return difficulties.front();
    }
    return *std::prev(harder);
}

}
