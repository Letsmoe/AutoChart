#include "installed_levels.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_songs.hpp"
#include "cover_art.hpp"
#include "main.hpp"
#include "paths.hpp"

#include "songcore/shared/SongCore.hpp"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <memory>

namespace autochart {
namespace {

constexpr const char* ownFolderPrefix = "AutoChart ";
// The list is rebuilt after each batch.
constexpr std::size_t coversPerBatch = 24;

bool comesBefore(const InstalledLevel& level, const InstalledLevel& other) {
    return std::ranges::lexicographical_compare(level.title, other.title, [](unsigned char character, unsigned char otherCharacter) {
        return std::tolower(character) < std::tolower(otherCharacter);
    });
}

bool isWorkInProgress(const std::filesystem::path& folder) {
    const auto roots = SongCore::API::Loading::GetRootCustomWIPLevelPaths();
    return std::ranges::find(roots, folder.parent_path()) != roots.end();
}

bool isFromOthers(const std::filesystem::path& folder) {
    return !folder.filename().string().starts_with(ownFolderPrefix) && !isWorkInProgress(folder);
}

std::filesystem::path coverFile(const std::filesystem::path& levelFolder) {
    return paths::installedCoverDirectory / (levelFolder.filename().string() + ".jpg");
}

bool hasPreparedCover(const std::filesystem::path& levelFolder) {
    const std::filesystem::path cover = coverFile(levelFolder);
    std::error_code failure;
    if (std::filesystem::exists(cover, failure)) {
        return true;
    }
    try {
        const std::filesystem::path image = readLevelContent(levelFolder).cover;
        return !image.empty() && writeSmallCover(image, cover);
    } catch (const UserError& unreadable) {
        logger.info("No cover for {}: {}", levelFolder.string(), unreadable.what());
        return false;
    }
}

}

InstalledLevels& InstalledLevels::instance() {
    static InstalledLevels levels;
    return levels;
}

void InstalledLevels::refresh() {
    known.clear();
    for (auto* level : SongCore::API::Loading::GetAllLevels()) {
        const std::filesystem::path folder(std::string(level->get_customLevelPath()));
        if (isFromOthers(folder)) {
            known.push_back({folder, static_cast<std::string>(level->songName), static_cast<std::string>(level->songAuthorName)});
        }
    }
    std::ranges::sort(known, comesBefore);

    waitingCovers.clear();
    for (const InstalledLevel& level : known) {
        if (!withCover.contains(level.folder) && !withoutCover.contains(level.folder)) {
            waitingCovers.push_back(level.folder);
        }
    }
    prepareNextCovers();
}

void InstalledLevels::pause() {
    waitingCovers.clear();
    coverLoader.cancel();
}

std::filesystem::path InstalledLevels::cover(const InstalledLevel& level) const {
    if (withCover.contains(level.folder)) {
        return coverFile(level.folder);
    }
    return paths::defaultCover;
}

const std::vector<Difficulty>& InstalledLevels::difficulties(const InstalledLevel& level) {
    const auto read = readDifficulties.find(level.folder);
    if (read != readDifficulties.end()) {
        return read->second;
    }
    std::vector<Difficulty>& difficulties = readDifficulties[level.folder];
    try {
        difficulties = readLevelContent(level.folder).difficulties;
    } catch (const UserError& failure) {
        logger.info("No difficulties of {}: {}", level.folder.string(), failure.what());
    }
    return difficulties;
}

void InstalledLevels::takeSong(const InstalledLevel& level) {
    taker.start([folder = level.folder](const CancellationToken&,
                                        const ProgressCallback&) { return autochart::takeSong(folder, paths::songDirectory).string(); },
                [this](JobOutcome outcome, const std::string& text) { finishTaking(outcome, text); });
}

bool InstalledLevels::isTaking() {
    return taker.status().isRunning;
}

// Does nothing while a batch is prepared; its end calls this again.
void InstalledLevels::prepareNextCovers() {
    if (waitingCovers.empty() || coverLoader.status().isRunning) {
        return;
    }
    const auto batchEnd = waitingCovers.begin() + static_cast<std::ptrdiff_t>(std::min(coversPerBatch, waitingCovers.size()));
    const Folders batch(waitingCovers.begin(), batchEnd);
    waitingCovers.erase(waitingCovers.begin(), batchEnd);

    const auto found = std::make_shared<Folders>();
    coverLoader.start(
        [batch, found](const CancellationToken& cancellation, const ProgressCallback&) {
            std::filesystem::create_directories(paths::installedCoverDirectory);
            std::ranges::copy_if(batch, std::back_inserter(*found), [&](const std::filesystem::path& folder) {
                cancellation.throwIfCancelled();
                return hasPreparedCover(folder);
            });
            return std::string();
        },
        [this, batch, found](JobOutcome outcome, const std::string&) { finishCovers(batch, *found, outcome); });
}

void InstalledLevels::finishCovers(const Folders& batch, const Folders& found, JobOutcome outcome) {
    withCover.insert(found.begin(), found.end());
    // The rest of a cancelled batch was not looked at.
    if (outcome != JobOutcome::Cancelled) {
        withoutCover.insert(batch.begin(), batch.end());
    }
    if (onChanged) {
        onChanged();
    }
    prepareNextCovers();
}

void InstalledLevels::finishTaking(JobOutcome outcome, const std::string& text) {
    if (outcome == JobOutcome::Succeeded) {
        onTaken(text);
        return;
    }
    onFailed(text);
}

}
