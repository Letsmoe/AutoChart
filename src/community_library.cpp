#include "community_library.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_writer.hpp"
#include "importer.hpp"
#include "main.hpp"
#include "paths.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "songcore/shared/SongCore.hpp"

#include <algorithm>
#include <iterator>
#include <memory>

namespace autochart {
namespace {

constexpr float typingPauseSeconds = 0.7f;
constexpr std::chrono::minutes answerLifetime{5};
// The list is rebuilt after each batch.
constexpr std::size_t coversPerBatch = 5;

using Levels = std::vector<CommunityLevel>;
using Paths = std::vector<std::filesystem::path>;

std::filesystem::path coverFile(const CommunityLevel& level) {
    return paths::communityCoverDirectory / (communityFolderName(level) + ".jpg");
}

auto sameLevel(const CommunityLevel& level) {
    return [&level](const CommunityLevel& other) { return other.id == level.id && other.version == level.version; };
}

// A missing cover is no reason to stop.
bool downloadCover(CommunitySite& site, const CommunityLevel& level, const CancellationToken& cancellation) {
    try {
        site.downloadCover(level, coverFile(level), cancellation);
        return true;
    } catch (const UserError& failure) {
        logger.info("No cover for {}: {}", level.id, failure.what());
        return false;
    }
}

Paths downloadCovers(CommunitySite& site, const Levels& levels, const CancellationToken& cancellation) {
    Paths covers;
    for (const CommunityLevel& level : levels) {
        if (downloadCover(site, level, cancellation)) {
            covers.push_back(coverFile(level));
        }
    }
    return covers;
}

void installLevel(CommunitySite& site, const CommunityLevel& level, const std::filesystem::path& levelsRoot,
                  const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    std::filesystem::remove_all(paths::downloadDirectory);
    site.downloadLevel(level, paths::downloadDirectory, cancellation, [&](double fraction) { reportProgress("Downloading", fraction); });
    const std::filesystem::path folder = publishLevel(paths::downloadDirectory, levelsRoot, communityFolderName(level));
    InstalledVersions(paths::communityVersions).remember(level);
    logger.info("Installed {}", folder.string());
}

}

CommunityLibrary& CommunityLibrary::instance() {
    static CommunityLibrary library;
    return library;
}

CommunityLibrary::CommunityLibrary() : levelsRoot(SongCore::API::Loading::GetPreferredCustomLevelPath()) {
    std::error_code failure;
    std::filesystem::remove_all(paths::communityCoverDirectory, failure);
    std::filesystem::create_directories(paths::communityCoverDirectory, failure);
}

bool CommunityLibrary::isAnswerFresh() const {
    return answeredAt && Clock::now() - *answeredAt < answerLifetime;
}

void CommunityLibrary::search(const std::string& newQuery) {
    const bool isAsked = wanted.has_value() || isAnswerFresh();
    if (newQuery == query && isAsked) {
        return;
    }
    query = newQuery;
    wanted = Request{query, 0};
    answeredAt.reset();
    nextPage = 0;
    hasMore = false;
    failedSearch.clear();
    found.clear();
    searcher.cancel();
    notify();
    if (query.empty()) {
        continueSearch();
        return;
    }
    BSML::MainThreadScheduler::ScheduleAfterTime(typingPauseSeconds, [this, newQuery] {
        if (newQuery == query) {
            continueSearch();
        }
    });
}

void CommunityLibrary::loadMore() {
    if (wanted) {
        return;
    }
    failedSearch.clear();
    wanted = Request{query, nextPage};
    continueSearch();
    notify();
}

SearchState CommunityLibrary::searchState() const {
    if (wanted) {
        return SearchState::Searching;
    }
    if (!failedSearch.empty()) {
        return SearchState::Failed;
    }
    if (hasMore) {
        return SearchState::HasMore;
    }
    return SearchState::Complete;
}

// A search that still runs calls this again when it ends.
void CommunityLibrary::continueSearch() {
    if (isPaused || !wanted) {
        return;
    }
    const auto page = std::make_shared<CommunityPage>();
    searcher.start(
        [this, request = *wanted, page](const CancellationToken& cancellation, const ProgressCallback&) {
            *page = site.search(request.query, request.page, cancellation);
            return std::string();
        },
        [this, request = *wanted, page](JobOutcome outcome, const std::string& text) { finishSearch(request, *page, outcome, text); });
}

void CommunityLibrary::finishSearch(const Request& request, const CommunityPage& page, JobOutcome outcome, const std::string& text) {
    if (request != wanted || outcome == JobOutcome::Cancelled) {
        continueSearch();
        return;
    }
    wanted.reset();
    if (outcome == JobOutcome::Failed) {
        failedSearch = text;
        notify();
        return;
    }
    answeredAt = Clock::now();
    nextPage = request.page + 1;
    hasMore = page.hasMore;
    addLevels(page);
    logger.info("The site has {} levels up to page {}", found.size(), request.page);
    loadCovers();
    notify();
}

void CommunityLibrary::rememberIfInstalled(const CommunityLevel& level) const {
    if (isInstalled(level)) {
        InstalledVersions(paths::communityVersions).remember(level);
    }
}

// Pages overlap when a level was published since the last one.
void CommunityLibrary::addLevels(const CommunityPage& page) {
    for (const CommunityLevel& level : page.levels) {
        rememberIfInstalled(level);
    }
    std::ranges::copy_if(page.levels, std::back_inserter(found),
                         [this](const CommunityLevel& level) { return std::ranges::none_of(found, sameLevel(level)); });
}

void CommunityLibrary::showCovers(Levels levels) {
    coveredLevels = std::move(levels);
    loadCovers();
}

void CommunityLibrary::addMissingCovers(const Levels& levels, Levels& batch) const {
    for (const CommunityLevel& level : levels) {
        const bool isMissing = !level.coverUrl.empty() && !triedCovers.contains(coverFile(level));
        const bool isInBatch = std::ranges::any_of(batch, sameLevel(level));
        if (isMissing && !isInBatch && batch.size() < coversPerBatch) {
            batch.push_back(level);
        }
    }
}

// Does nothing while a batch is loaded; its end calls this again.
void CommunityLibrary::loadCovers() {
    Levels batch;
    addMissingCovers(coveredLevels, batch);
    addMissingCovers(found, batch);
    if (isPaused || batch.empty()) {
        return;
    }
    const auto covers = std::make_shared<Paths>();
    coverLoader.start(
        [this, batch, covers](const CancellationToken& cancellation, const ProgressCallback&) {
            *covers = downloadCovers(site, batch, cancellation);
            return std::string();
        },
        [this, batch, covers](JobOutcome outcome, const std::string&) {
            if (outcome != JobOutcome::Cancelled) {
                std::ranges::transform(batch, std::inserter(triedCovers, triedCovers.end()), coverFile);
            }
            loadedCovers.insert(covers->begin(), covers->end());
            loadCovers();
            notify();
        });
}

std::filesystem::path CommunityLibrary::cover(const CommunityLevel& level) const {
    const std::filesystem::path file = coverFile(level);
    if (loadedCovers.contains(file)) {
        return file;
    }
    return paths::defaultCover;
}

void CommunityLibrary::download(const CommunityLevel& level) {
    failedDownloads.erase(level.id);
    if (!isDownloading(level) && !isInstalled(level)) {
        downloads.push_back(level);
    }
    continueDownloads();
    notify();
}

void CommunityLibrary::cancelDownload(const CommunityLevel& level) {
    const bool isRunning = !downloads.empty() && sameLevel(level)(downloads.front());
    dequeue(level);
    if (isRunning) {
        downloader.cancel();
    }
    notify();
}

bool CommunityLibrary::isDownloading(const CommunityLevel& level) const {
    return std::ranges::any_of(downloads, sameLevel(level));
}

double CommunityLibrary::downloadProgress(const CommunityLevel& level) {
    if (downloads.empty() || !sameLevel(level)(downloads.front())) {
        return 0;
    }
    return downloader.status().fraction;
}

std::string CommunityLibrary::downloadFailure(const CommunityLevel& level) const {
    const auto failure = failedDownloads.find(level.id);
    if (failure == failedDownloads.end()) {
        return "";
    }
    return failure->second;
}

void CommunityLibrary::dequeue(const CommunityLevel& level) {
    std::erase_if(downloads, sameLevel(level));
}

// A download that still runs calls this again when it ends.
void CommunityLibrary::continueDownloads() {
    if (isPaused || downloads.empty()) {
        return;
    }
    downloader.start(
        [this, level = downloads.front()](const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
            installLevel(site, level, levelsRoot, cancellation, reportProgress);
            return std::string();
        },
        [this, level = downloads.front()](JobOutcome outcome, const std::string& text) { finishDownload(level, outcome, text); });
}

// A cancelled level that is still queued was only interrupted.
void CommunityLibrary::finishDownload(const CommunityLevel& level, JobOutcome outcome, const std::string& text) {
    if (outcome != JobOutcome::Cancelled) {
        dequeue(level);
    }
    if (outcome == JobOutcome::Failed) {
        failedDownloads[level.id] = text;
    }
    if (outcome == JobOutcome::Succeeded) {
        Importer::instance().loadAddedLevel();
    }
    continueDownloads();
    if (onDownloadEnded) {
        onDownloadEnded(outcome);
    }
    notify();
}

bool CommunityLibrary::isInstalled(const CommunityLevel& level) const {
    std::error_code failure;
    return std::filesystem::exists(levelFolder(level), failure);
}

std::filesystem::path CommunityLibrary::levelFolder(const CommunityLevel& level) const {
    return levelsRoot / communityFolderName(level);
}

std::optional<std::filesystem::path> CommunityLibrary::songFile(const CommunityLevel& level) const {
    std::error_code failure;
    for (const auto& file : std::filesystem::directory_iterator(levelFolder(level), failure)) {
        const std::string extension = file.path().extension().string();
        if (extension == ".egg" || extension == ".ogg") {
            return file.path();
        }
    }
    return std::nullopt;
}

void CommunityLibrary::resume() {
    isPaused = false;
    continueSearch();
    loadCovers();
    continueDownloads();
}

void CommunityLibrary::pause() {
    isPaused = true;
    searcher.cancel();
    coverLoader.cancel();
    downloader.cancel();
}

void CommunityLibrary::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
