#include "autochart/level_sync.hpp"

#include "autochart/community_levels.hpp"
#include "autochart/import_queue.hpp"
#include "autochart/level_archive.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/path_text.hpp"
#include "autochart/sha256.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <span>
#include <tuple>

namespace autochart {
namespace {

constexpr std::size_t maxFolderSongNameBytes = 30;
constexpr std::size_t idDigitsInFolderName = 8;

bool isCompleteLevel(const std::filesystem::path& folder) {
    const std::vector<std::filesystem::path> files = levelFiles(folder);
    const bool hasSong = std::ranges::any_of(
        files, [](const std::filesystem::path& file) { return file.extension() == ".egg" || file.extension() == ".ogg"; });
    return hasSong && std::filesystem::exists(folder / "Info.dat");
}

// 32 hexadecimal digits.
std::string newLevelId() {
    std::random_device random;
    std::string id;
    for (int part = 0; part < 4; part++) {
        std::array<char, 9> digits{};
        std::snprintf(digits.data(), digits.size(), "%08x", static_cast<unsigned>(random()));
        id += digits.data();
    }
    return id;
}

// Another one for every revision, as the game does not read a folder's level again.
std::string accountFolderName(const ListedLevel& level) {
    return std::string(siteFolderPrefix) + "AutoChart account " + sanitizedFileName(level.songName, maxFolderSongNameBytes) + " " +
           level.id.substr(0, idDigitsInFolderName) + " r" + std::to_string(level.revision);
}

// The names the level itself has, which are the ones a song is matched with.
void readSongNames(const std::filesystem::path& folder, SyncedLevel& level) {
    std::ifstream file(folder / "Info.dat", std::ios::binary);
    const nlohmann::json info = nlohmann::json::parse(file, nullptr, false);
    if (!info.is_object()) {
        return;
    }
    level.songName = info.value("_songName", level.songName);
    level.songAuthorName = info.value("_songAuthorName", level.songAuthorName);
}

const ListedLevel* findListed(const LevelList& account, const std::string& id) {
    const auto found = std::ranges::find(account.levels, id, &ListedLevel::id);
    if (found == account.levels.end()) {
        return nullptr;
    }
    return &*found;
}

bool hasPart(const SyncedLevel& level, const std::string& folder) {
    return std::ranges::find(level.parts, folder, &LevelPart::folder) != level.parts.end();
}

std::string contentHash(const std::vector<LevelPart>& parts) {
    if (parts.size() == 1) {
        return parts.front().hash;
    }
    std::string hashes;
    for (const LevelPart& part : parts) {
        hashes += part.hash + "\n";
    }
    return sha256(std::as_bytes(std::span(hashes)));
}

// One level's failure does not keep the others from being transferred.
template <typename Step>
void attempt(SyncResult& result, const Step& step) {
    try {
        step();
    } catch (const AccountUnlinked&) {
        throw;
    } catch (const UserError&) {
        result.levelsFailed++;
    } catch (const std::filesystem::filesystem_error&) {
        result.levelsFailed++;
    }
}

}

void LevelSync::run(const std::string& token, const SyncSettings& settings, SyncResult& result, const CancellationToken& cancellation,
                    const SyncProgress& reportStep) {
    if (!settings.isDownloading && !settings.isUploading) {
        return;
    }
    const std::optional<LevelList> account = site.levels(token, cancellation);
    if (!account) {
        return;
    }
    journal = levelJournalFile(folders.journals, account->accountId);
    levels = readLevelJournal(journal);
    const Run run{token, *account, result, cancellation, reportStep};
    if (!settings.isUploading) {
        forgetInterruptedMerges();
    }
    // Uploading first: the site recognises an upload whose answer got lost, which else would look like a change.
    if (settings.isUploading) {
        trackGeneratedLevels();
        mergeSameSongs(run);
        uploadLevels(run);
        removeMergedLevels(run);
    }
    if (settings.isDownloading) {
        downloadLevels(run);
    }
}

bool LevelSync::isComplete(const LevelPart& part) const {
    return isCompleteLevel(folders.levels / utf8Path(part.folder));
}

bool LevelSync::isChanged(const LevelPart& part) const {
    return isComplete(part) && levelContentHash(folders.levels / utf8Path(part.folder)) != part.hash;
}

std::vector<LevelPart> LevelSync::currentParts(const SyncedLevel& level) const {
    std::vector<LevelPart> current = level.parts;
    for (LevelPart& part : current) {
        part.hash = levelContentHash(folders.levels / utf8Path(part.folder));
    }
    return current;
}

void LevelSync::trackGeneratedLevels() {
    for (const std::string& name : importedLevelNames(folders.importJournal)) {
        const bool isTracked = std::ranges::any_of(levels, [&](const SyncedLevel& level) { return hasPart(level, name); });
        if (!isTracked && isCompleteLevel(folders.levels / utf8Path(name))) {
            SyncedLevel level{.parts = {{.folder = name, .hash = ""}}};
            readSongNames(folders.levels / utf8Path(name), level);
            levels.push_back(std::move(level));
        }
    }
}

bool LevelSync::isAccountStillFull(const LevelList& account) {
    const int size = static_cast<int>(account.levels.size());
    for (SyncedLevel& level : levels) {
        if (size < level.accountSizeWhenFull) {
            level.accountSizeWhenFull = 0;
        }
    }
    return std::ranges::any_of(levels, [](const SyncedLevel& level) { return level.accountSizeWhenFull > 0; });
}

void LevelSync::uploadLevels(const Run& run) {
    bool hasRoom = true;
    for (std::size_t index = 0; hasRoom && index < levels.size(); index++) {
        run.cancellation.throwIfCancelled();
        attempt(run.result, [&] { hasRoom = uploadLevel(run, index); });
    }
    run.result.isAccountFull = run.result.isAccountFull || !hasRoom;
}

bool LevelSync::uploadLevel(const Run& run, std::size_t index) {
    SyncedLevel& level = levels[index];
    // Without a part that was deleted on the headset, the account would lose it too.
    if (level.parts.empty() || !std::ranges::all_of(level.parts, [&](const LevelPart& part) { return isComplete(part); })) {
        return true;
    }
    if (std::ranges::any_of(level.parts, [&](const LevelPart& part) { return unansweredFolders.contains(part.folder); })) {
        return true;
    }
    const std::vector<LevelPart> current = currentParts(level);
    const bool isConfirmed = level.revision > 0;
    if (contentHash(current) == level.refusedHash || (isConfirmed && current == level.parts)) {
        return true;
    }
    // A new level is not sent over and over to an account without room.
    if (!isConfirmed && isAccountStillFull(run.account)) {
        run.result.isAccountFull = true;
        return true;
    }
    // Deleted in the account and made anew since: a new level.
    if (isConfirmed && !findListed(run.account, level.id)) {
        level.id.clear();
        level.revision = 0;
    }
    return sendLevel(run, index, current);
}

bool LevelSync::sendLevel(const Run& run, std::size_t index, const std::vector<LevelPart>& current) {
    if (levels[index].id.empty()) {
        // Remembered before sending, so that a lost answer does not make a second level.
        levels[index].id = newLevelId();
        save();
    }
    SyncedLevel& level = levels[index];
    const LevelUpload upload = transfer(run, level);
    if (upload.result == LevelUploadResult::Conflict) {
        keepBoth(index);
        return true;
    }
    if (upload.result == LevelUploadResult::AccountIsFull) {
        level.accountSizeWhenFull = static_cast<int>(run.account.levels.size()) + createdLevels;
    }
    if (upload.result == LevelUploadResult::Refused) {
        level.refusedHash = contentHash(current);
    }
    if (upload.result == LevelUploadResult::Saved) {
        confirm(run, level, current, upload.revision);
    }
    save();
    return upload.result != LevelUploadResult::AccountIsFull;
}

LevelUpload LevelSync::transfer(const Run& run, const SyncedLevel& level) {
    std::vector<std::filesystem::path> sources;
    std::ranges::transform(level.parts, std::back_inserter(sources),
                           [&](const LevelPart& part) { return folders.levels / utf8Path(part.folder); });
    std::filesystem::path packed = sources.front();
    if (sources.size() > 1) {
        mergeLevels(sources, folders.temporary);
        packed = folders.temporary;
    }
    std::string archive = packLevel(packed);
    std::filesystem::remove_all(folders.temporary);
    if (archive.size() > maxLevelUploadBytes) {
        return {.result = LevelUploadResult::Refused};
    }
    run.reportStep("Saving the level of " + level.songName);
    return site.saveLevel(run.token, level.id, level.revision, std::move(archive), run.cancellation);
}

void LevelSync::confirm(const Run& run, SyncedLevel& level, const std::vector<LevelPart>& sent, int revision) {
    if (level.revision == 0) {
        createdLevels++;
    }
    level.revision = revision;
    level.parts = sent;
    level.refusedHash.clear();
    run.result.levelsUploaded++;
}

void LevelSync::keepBoth(std::size_t index) {
    const SyncedLevel level = levels[index];
    std::erase_if(levels[index].parts, [&](const LevelPart& part) { return isChanged(part); });
    if (levels[index].parts.empty()) {
        levels[index].revision = 0;
    }
    for (const LevelPart& part : level.parts) {
        if (!hasPart(levels[index], part.folder)) {
            levels.push_back(
                {.parts = {{.folder = part.folder, .hash = ""}}, .songName = level.songName, .songAuthorName = level.songAuthorName});
        }
    }
    save();
}

void LevelSync::forgetInterruptedMerges() {
    for (SyncedLevel& level : levels) {
        level.isMerging = false;
    }
}

bool LevelSync::isReadyToMerge(const Run& run, const SyncedLevel& level) const {
    const bool isWhole = !level.parts.empty() && std::ranges::all_of(level.parts, [&](const LevelPart& part) { return isComplete(part); });
    if (!isWhole || !level.refusedHash.empty()) {
        return false;
    }
    if (level.id.empty() || level.isMerging) {
        return true;
    }
    const ListedLevel* listed = findListed(run.account, level.id);
    return listed != nullptr && listed->revision == level.revision;
}

std::optional<MergeableLevel> LevelSync::describe(const SyncedLevel& level) const {
    std::optional<MergeableLevel> whole = mergeableLevel(folders.levels / utf8Path(level.parts.front().folder));
    for (std::size_t index = 1; whole && index < level.parts.size(); index++) {
        std::optional<MergeableLevel> part = mergeableLevel(folders.levels / utf8Path(level.parts[index].folder));
        if (!part) {
            return std::nullopt;
        }
        whole->difficulties.merge(part->difficulties);
    }
    return whole;
}

std::vector<LevelSync::MergeCandidate> LevelSync::mergeCandidates(const Run& run) const {
    const std::set<std::string> generatedNames = importedLevelNames(folders.importJournal);
    std::vector<MergeCandidate> candidates;
    for (std::size_t index = 0; index < levels.size(); index++) {
        const SyncedLevel& level = levels[index];
        if (!isReadyToMerge(run, level)) {
            continue;
        }
        const bool isGenerated =
            std::ranges::all_of(level.parts, [&](const LevelPart& part) { return generatedNames.contains(part.folder); });
        if (std::optional<MergeableLevel> description = describe(level)) {
            candidates.push_back(
                {.index = index, .isGenerated = isGenerated, .isNew = level.revision == 0, .level = std::move(*description)});
        }
    }
    std::ranges::stable_sort(candidates, {}, [&](const MergeCandidate& candidate) {
        return std::tuple(!levels[candidate.index].isMerging, candidate.isGenerated, candidate.isNew);
    });
    return candidates;
}

std::vector<std::size_t> LevelSync::takeSources(MergeCandidate& target, std::vector<MergeCandidate>& candidates) {
    std::vector<std::size_t> sources;
    std::erase_if(candidates, [&](MergeCandidate& candidate) {
        if (!candidate.isGenerated || !canMerge(target.level, candidate.level)) {
            return false;
        }
        sources.push_back(candidate.index);
        target.level.difficulties.merge(candidate.level.difficulties);
        return true;
    });
    return sources;
}

void LevelSync::mergeFirst(const Run& run, std::vector<MergeCandidate>& candidates) {
    MergeCandidate target = std::move(candidates.front());
    candidates.erase(candidates.begin());
    const std::vector<std::size_t> sources = takeSources(target, candidates);
    if (!sources.empty()) {
        mergeInto(run, target.index, sources);
    }
}

void LevelSync::mergeSameSongs(const Run& run) {
    std::vector<MergeCandidate> candidates = mergeCandidates(run);
    forgetInterruptedMerges();
    while (!candidates.empty()) {
        run.cancellation.throwIfCancelled();
        attempt(run.result, [&] { mergeFirst(run, candidates); });
    }
    std::erase_if(levels, [](const SyncedLevel& level) { return level.id.empty() && level.parts.empty(); });
    save();
}

void LevelSync::mergeInto(const Run& run, std::size_t target, const std::vector<std::size_t>& sources) {
    if (levels[target].revision == 0 && isAccountStillFull(run.account)) {
        return;
    }
    SyncedLevel& level = levels[target];
    if (level.id.empty()) {
        level.id = newLevelId();
    }
    // Remembered before sending, so that the same is sent again after a lost answer.
    level.isMerging = true;
    save();
    SyncedLevel whole = level;
    whole.isMerging = false;
    for (std::size_t source : sources) {
        std::ranges::copy(levels[source].parts, std::back_inserter(whole.parts));
    }
    const std::vector<LevelPart> sent = currentParts(whole);
    for (const LevelPart& part : sent) {
        unansweredFolders.insert(part.folder);
    }
    const LevelUpload upload = transfer(run, whole);
    for (const LevelPart& part : sent) {
        unansweredFolders.erase(part.folder);
    }
    level.isMerging = false;
    if (upload.result != LevelUploadResult::Saved) {
        // Each level goes its own way.
        if (level.revision == 0) {
            level.id.clear();
        }
        save();
        return;
    }
    confirm(run, whole, sent, upload.revision);
    level = std::move(whole);
    for (std::size_t source : sources) {
        levels[source].parts.clear();
        levels[source].mergedInto = level.id;
    }
    save();
}

void LevelSync::removeMergedLevel(const Run& run, SyncedLevel& level) {
    const ListedLevel* listed = findListed(run.account, level.id);
    if (level.mergedInto.empty() || listed == nullptr || listed->revision != level.revision) {
        return;
    }
    if (!site.removeMergedLevel(run.token, level.id, level.revision, level.mergedInto, run.cancellation)) {
        level.mergedInto.clear();
    }
}

void LevelSync::removeMergedLevels(const Run& run) {
    for (SyncedLevel& level : levels) {
        attempt(run.result, [&] { removeMergedLevel(run, level); });
    }
    std::erase_if(levels, [&](const SyncedLevel& level) { return !level.mergedInto.empty() && !findListed(run.account, level.id); });
    save();
}

void LevelSync::downloadLevels(const Run& run) {
    for (const ListedLevel& listed : run.account.levels) {
        run.cancellation.throwIfCancelled();
        if (!listed.hasSong) {
            continue;
        }
        attempt(run.result, [&] { downloadLevel(run, listed); });
    }
}

std::size_t LevelSync::entryOf(const std::string& id) {
    const auto found = std::ranges::find(levels, id, &SyncedLevel::id);
    if (found != levels.end()) {
        return static_cast<std::size_t>(found - levels.begin());
    }
    levels.push_back({.id = id});
    return levels.size() - 1;
}

void LevelSync::downloadLevel(const Run& run, const ListedLevel& listed) {
    const std::size_t index = entryOf(listed.id);
    // Without a revision but with a folder it is an upload that still has to be confirmed.
    const bool isUnconfirmed = levels[index].isMerging || (levels[index].revision == 0 && !levels[index].parts.empty());
    if (isUnconfirmed || levels[index].revision >= listed.revision) {
        return;
    }
    if (std::ranges::any_of(levels[index].parts, [&](const LevelPart& part) { return isChanged(part); })) {
        keepBoth(index);
    }
    const std::string folderName = accountFolderName(listed);
    const bool isInstalled = std::filesystem::exists(folders.levels / utf8Path(folderName) / "Info.dat");
    const std::vector<LevelPart>& previous = levels[index].parts;
    const bool isDeletedHere = !previous.empty() && std::ranges::none_of(previous, [&](const LevelPart& part) {
        return std::filesystem::exists(folders.levels / utf8Path(part.folder) / "Info.dat");
    });
    if (!isInstalled && (isDeletedHere || !install(run, listed, folders.levels / utf8Path(folderName)))) {
        return;
    }
    adopt(index, listed, folderName);
    if (!isInstalled) {
        run.result.levelsDownloaded++;
    }
}

// The level appears under its name only once it is complete.
bool LevelSync::install(const Run& run, const ListedLevel& listed, const std::filesystem::path& destination) {
    run.reportStep("Getting the level of " + listed.songName);
    const std::optional<std::vector<std::byte>> archive = site.downloadLevel(run.token, listed.id, run.cancellation);
    if (!archive) {
        return false;
    }
    std::filesystem::remove_all(folders.temporary);
    unpackLevel(*archive, folders.temporary);
    if (!isCompleteLevel(folders.temporary)) {
        throw UserError("The downloaded level is damaged");
    }
    std::filesystem::create_directories(folders.levels);
    std::filesystem::remove_all(destination);
    std::filesystem::rename(folders.temporary, destination);
    return true;
}

void LevelSync::adopt(std::size_t index, const ListedLevel& listed, const std::string& folderName) {
    SyncedLevel& level = levels[index];
    for (const LevelPart& part : level.parts) {
        if (part.folder != folderName) {
            std::filesystem::remove_all(folders.levels / utf8Path(part.folder));
        }
    }
    level.parts = {{.folder = folderName, .hash = levelContentHash(folders.levels / utf8Path(folderName))}};
    level.revision = listed.revision;
    level.mergedInto.clear();
    level.refusedHash.clear();
    level.songName = listed.songName;
    level.songAuthorName = listed.songAuthorName;
    readSongNames(folders.levels / utf8Path(folderName), level);
    save();
}

void syncAccount(AccountSite& site, const std::string& token, const SyncSettings& settings, const SyncPlaces& places, SyncResult& result,
                 const CancellationToken& cancellation, const SyncProgress& reportStep) {
    LevelSync(site, places.levels).run(token, settings, result, cancellation, reportStep);
    SongSync(site, places.songs).run(token, settings, result, cancellation, reportStep);
}

}
