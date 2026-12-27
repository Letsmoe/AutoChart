#include "saber_library.hpp"

#include "main.hpp"
#include "paths.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include <algorithm>
#include <memory>

namespace autochart {
namespace {

constexpr float typingPauseSeconds = 0.7f;

std::filesystem::path emptyViewDirectory() {
    std::error_code failure;
    std::filesystem::remove_all(paths::viewedSaberDirectory, failure);
    return paths::viewedSaberDirectory;
}

}

SaberLibrary& SaberLibrary::instance() {
    static SaberLibrary library;
    return library;
}

SaberLibrary::SaberLibrary() : installedSabers(paths::saberDirectory), viewedSabers(emptyViewDirectory()) {}

void SaberLibrary::search(const std::string& newQuery) {
    if (query == newQuery) {
        return;
    }
    const bool isFirstSearch = !query.has_value();
    query = newQuery;
    wantedPage = 0;
    isMoreThere = false;
    failedSearch.clear();
    found.clear();
    searcher.cancel();
    notify();
    if (isFirstSearch) {
        continueSearch();
        return;
    }
    BSML::MainThreadScheduler::ScheduleAfterTime(typingPauseSeconds, [this, newQuery] {
        if (query == newQuery) {
            continueSearch();
        }
    });
}

void SaberLibrary::loadMore() {
    if (wantedPage || !query) {
        return;
    }
    failedSearch.clear();
    wantedPage = nextPage;
    continueSearch();
    notify();
}

// A search that still runs calls this again when it ends.
void SaberLibrary::continueSearch() {
    if (isPaused || !wantedPage) {
        return;
    }
    const auto page = std::make_shared<SiteSaberPage>();
    searcher.start(
        [this, wanted = *query, number = *wantedPage, page](const CancellationToken& cancellation, const ProgressCallback&) {
            *page = site.search(wanted, number, cancellation);
            return std::string();
        },
        [this, wanted = *query, page](JobOutcome outcome, const std::string& text) { finishSearch(wanted, *page, outcome, text); });
}

void SaberLibrary::finishSearch(const std::string& answeredQuery, const SiteSaberPage& page, JobOutcome outcome, const std::string& text) {
    if (answeredQuery != query || outcome == JobOutcome::Cancelled) {
        continueSearch();
        return;
    }
    nextPage = *wantedPage;
    wantedPage.reset();
    if (outcome == JobOutcome::Failed) {
        failedSearch = text;
        notify();
        return;
    }
    nextPage++;
    isMoreThere = page.hasMore;
    // Pages overlap when a saber was published since the last one.
    std::ranges::copy_if(page.sabers, std::back_inserter(found),
                         [this](const SiteSaber& saber) { return !std::ranges::contains(found, saber.id, &SiteSaber::id); });
    notify();
}

void SaberLibrary::download(const SiteSaber& saber) {
    if (downloadedId) {
        return;
    }
    failedDownloads.erase(saber.id);
    const bool isStarted = downloader.start(
        [this, saber](const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
            site.download(saber, installedSabers, cancellation, [&](double fraction) { reportProgress("Downloading", fraction); });
            return std::string();
        },
        [this, id = saber.id](JobOutcome outcome, const std::string& text) { finishDownload(id, outcome, text); });
    if (isStarted) {
        downloadedId = saber.id;
    }
    notify();
}

void SaberLibrary::cancelDownload() {
    downloader.cancel();
}

bool SaberLibrary::isDownloading(const std::string& saberId) const {
    return downloadedId == saberId;
}

double SaberLibrary::downloadProgress() {
    return downloader.status().fraction;
}

std::string SaberLibrary::downloadFailure(const std::string& saberId) const {
    const auto failure = failedDownloads.find(saberId);
    if (failure == failedDownloads.end()) {
        return "";
    }
    return failure->second;
}

void SaberLibrary::finishDownload(const std::string& saberId, JobOutcome outcome, const std::string& text) {
    downloadedId.reset();
    if (outcome == JobOutcome::Failed) {
        failedDownloads[saberId] = text;
    }
    logger.info("Download of saber {} ended: {}", saberId, text);
    notify();
}

void SaberLibrary::loadView(const SiteSaber& saber) {
    if (isLoadingView(saber.id) || viewedSabers.isInstalled(saber.id)) {
        return;
    }
    wantedView = saber;
    viewer.cancel();
    continueView();
}

bool SaberLibrary::isLoadingView(const std::string& saberId) const {
    return wantedView && wantedView->id == saberId;
}

// Does nothing while another view is loading, which calls this again when it ends.
void SaberLibrary::continueView() {
    if (isPaused || !wantedView) {
        return;
    }
    viewer.start(
        [this, saber = *wantedView](const CancellationToken& cancellation, const ProgressCallback&) {
            site.download(saber, viewedSabers, cancellation, [](double) {});
            return std::string();
        },
        [this, id = wantedView->id](JobOutcome outcome, const std::string&) { finishView(id, outcome); });
}

void SaberLibrary::finishView(const std::string& saberId, JobOutcome outcome) {
    if (!isLoadingView(saberId) || outcome == JobOutcome::Cancelled) {
        continueView();
        return;
    }
    wantedView.reset();
    notify();
}

std::optional<SaberMesh> SaberLibrary::mesh(const SaberChoice& choice) const {
    if (std::optional<SaberMesh> installed = installedSabers.mesh(choice, std::nullopt)) {
        return installed;
    }
    return viewedSabers.mesh(choice, std::nullopt);
}

void SaberLibrary::resume() {
    isPaused = false;
    continueSearch();
    continueView();
}

void SaberLibrary::pause() {
    isPaused = true;
    searcher.cancel();
    downloader.cancel();
    viewer.cancel();
}

void SaberLibrary::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
