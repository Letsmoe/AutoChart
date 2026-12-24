#include "online_library.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_writer.hpp"
#include "cover_art.hpp"
#include "importer.hpp"
#include "main.hpp"
#include "paths.hpp"
#include "song_preview.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

namespace autochart {
namespace {

constexpr float typingPauseSeconds = 0.7f;

struct CoverRequest {
    std::string url;
    std::filesystem::path destination;
};

void downloadCover(HttpClient& client, const CoverRequest& cover, const CancellationToken& cancellation) {
    try {
        downloadFile(client, cover.url, cover.destination, cancellation, [](double) {});
        makeCoverSquare(cover.destination);
    } catch (const UserError& failure) {
        logger.info("No cover: {}", failure.what());
    }
}

std::string downloadCovers(HttpClient& client, const std::vector<CoverRequest>& covers, const CancellationToken& cancellation) {
    for (const CoverRequest& cover : covers) {
        downloadCover(client, cover, cancellation);
    }
    return "";
}

}

OnlineLibrary& OnlineLibrary::instance() {
    static OnlineLibrary library;
    return library;
}

OnlineLibrary::OnlineLibrary() {
    std::error_code failure;
    std::filesystem::remove_all(paths::onlineCoverDirectory, failure);
    std::filesystem::create_directories(paths::onlineCoverDirectory, failure);
}

void OnlineLibrary::search(const std::string& query) {
    if (query == wantedQuery && searchFailure.empty()) {
        return;
    }
    wantedQuery = query;
    answeredQuery.clear();
    searchFailure.clear();
    songs.clear();
    searcher.cancel();
    BSML::MainThreadScheduler::ScheduleAfterTime(typingPauseSeconds, [this, query] {
        if (query == wantedQuery) {
            continueSearch();
        }
    });
    notify();
}

std::string OnlineLibrary::message() const {
    if (wantedQuery.empty()) {
        return "Type a song or an artist into the search";
    }
    if (isSearching()) {
        return "Searching";
    }
    if (!searchFailure.empty()) {
        return searchFailure;
    }
    if (songs.empty()) {
        return "Nothing found";
    }
    return "";
}

void OnlineLibrary::download(const OnlineSong& song) {
    queue.request(song);
    continueDownloads();
    notify();
}

void OnlineLibrary::cancelDownload(const OnlineSong& song) {
    const Download* download = queue.find(song.videoId);
    const bool isRunning = download && download->state == DownloadState::Downloading;
    queue.remove(song.videoId);
    if (isRunning) {
        downloader.cancel();
    }
    notify();
}

std::filesystem::path OnlineLibrary::songPath(const OnlineSong& song) const {
    return onlineSongPath(paths::songDirectory, song);
}

std::filesystem::path OnlineLibrary::coverPath(const OnlineSong& song) const {
    return paths::onlineCoverDirectory / (sanitizedFileName(song.videoId) + ".jpg");
}

void OnlineLibrary::resume() {
    isPaused = false;
    continueSearch();
    loadCovers();
    continueDownloads();
}

void OnlineLibrary::pause() {
    isPaused = true;
    searcher.cancel();
    coverLoader.cancel();
    downloader.cancel();
}

// A search that still runs calls this again when it ends.
void OnlineLibrary::continueSearch() {
    if (isPaused || !isSearching()) {
        return;
    }
    const auto found = std::make_shared<std::vector<OnlineSong>>();
    searcher.start(
        [this, query = wantedQuery, found](const CancellationToken& cancellation, const ProgressCallback&) {
            *found = searchService.search(query, cancellation);
            return std::string();
        },
        [this, query = wantedQuery, found](JobOutcome outcome, const std::string& text) { finishSearch(query, *found, outcome, text); });
}

void OnlineLibrary::finishSearch(const std::string& query, const std::vector<OnlineSong>& found, JobOutcome outcome,
                                 const std::string& text) {
    if (query != wantedQuery || outcome == JobOutcome::Cancelled) {
        continueSearch();
        return;
    }
    answeredQuery = query;
    songs = found;
    if (outcome == JobOutcome::Failed) {
        searchFailure = text;
    }
    logger.info("Found {} songs online", songs.size());
    coverLoader.cancel();
    loadCovers();
    notify();
}

// Covers of an earlier search that are still loading are waited for; their end calls this again.
void OnlineLibrary::loadCovers() {
    std::vector<CoverRequest> missing;
    for (const OnlineSong& song : songs) {
        std::error_code failure;
        if (!song.coverUrl.empty() && !std::filesystem::exists(coverPath(song), failure)) {
            missing.push_back({song.coverUrl, coverPath(song)});
        }
    }
    if (isPaused || missing.empty()) {
        return;
    }
    coverLoader.start([this, missing](const CancellationToken& cancellation,
                                      const ProgressCallback&) { return downloadCovers(client, missing, cancellation); },
                      [this](JobOutcome outcome, const std::string&) {
                          if (outcome == JobOutcome::Cancelled) {
                              loadCovers();
                          }
                          notify();
                      });
}

void OnlineLibrary::continueDownloads() {
    const std::optional<OnlineSong> song = queue.next();
    if (isPaused || !song) {
        return;
    }
    const bool hasStarted = downloader.start(
        [this, song = *song, listenedTo = SongPreview::instance().downloadPath(*song), destination = songPath(*song)](
            const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
            reportProgress("Asking YouTube for the song", 0);
            downloadSong(client, downloadService, song, listenedTo, destination, cancellation,
                         [&](double fraction) { reportProgress("Downloading", fraction); });
            return std::string();
        },
        [this, song = *song](JobOutcome outcome, const std::string& text) { finishDownload(song, outcome, text); });
    if (hasStarted) {
        queue.started(song->videoId);
    }
}

void OnlineLibrary::finishDownload(const OnlineSong& song, JobOutcome outcome, const std::string& text) {
    if (outcome == JobOutcome::Succeeded) {
        logger.info("Downloaded {}", songPath(song).string());
        queue.remove(song.videoId);
        Importer::instance().addSong(songPath(song));
    }
    if (outcome == JobOutcome::Failed) {
        queue.failed(song.videoId, text);
    }
    if (outcome == JobOutcome::Cancelled) {
        queue.interrupted(song.videoId);
    }
    continueDownloads();
    notify();
}

void OnlineLibrary::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
