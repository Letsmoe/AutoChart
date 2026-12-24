#pragma once

#include "android_http_client.hpp"
#include "autochart/download_queue.hpp"
#include "autochart/online_songs.hpp"
#include "job_runner.hpp"

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace autochart {

// Searches YouTube Music and downloads the songs the player asks for, which the importer then takes over.
// Main thread only.
class OnlineLibrary {
public:
    static OnlineLibrary& instance();

    // Replaces the results, once the query has not changed for a moment: the keyboard reports every letter.
    // Does nothing if the query was answered already.
    void search(const std::string& query);
    const std::vector<OnlineSong>& results() const {
        return songs;
    }
    // Why there are no results; empty if there are some.
    std::string message() const;

    void download(const OnlineSong& song);
    void cancelDownload(const OnlineSong& song);
    // Null if the song was not asked for or is stored already.
    const Download* findDownload(const OnlineSong& song) const {
        return queue.find(song.videoId);
    }
    JobStatus downloadStatus() {
        return downloader.status();
    }

    // Where the song is once it is downloaded.
    std::filesystem::path songPath(const OnlineSong& song) const;
    // A small cover for lists, which appears some time after the search.
    std::filesystem::path coverPath(const OnlineSong& song) const;

    void resume();
    void pause();

    // Called when the results, a cover or a song's state changed.
    std::function<void()> onChanged;
    void onDownloadProgress(const std::function<void()>& listener) {
        downloader.onStatusChanged = listener;
    }

private:
    OnlineLibrary();

    bool isSearching() const {
        return wantedQuery != answeredQuery;
    }
    void continueSearch();
    void finishSearch(const std::string& query, const std::vector<OnlineSong>& found, JobOutcome outcome, const std::string& text);
    void loadCovers();
    void continueDownloads();
    void finishDownload(const OnlineSong& song, JobOutcome outcome, const std::string& text);
    void notify();

    AndroidHttpClient client;
    // Each is used by one job at a time.
    YouTubeMusic searchService{client};
    YouTubeMusic downloadService{client};
    JobRunner searcher;
    JobRunner coverLoader;
    JobRunner downloader;

    std::string wantedQuery;
    std::string answeredQuery;
    std::string searchFailure;
    std::vector<OnlineSong> songs;
    DownloadQueue queue;
    bool isPaused = false;
};

}
