#include "autochart/download_queue.hpp"

#include <algorithm>

namespace autochart {

void DownloadQueue::request(const OnlineSong& song) {
    const Download* known = find(song.videoId);
    if (known && known->state != DownloadState::Failed) {
        return;
    }
    remove(song.videoId);
    downloads.push_back({song});
}

void DownloadQueue::remove(const std::string& videoId) {
    std::erase_if(downloads, [&](const Download& download) { return download.song.videoId == videoId; });
}

std::optional<OnlineSong> DownloadQueue::next() const {
    const auto waiting = std::ranges::find(downloads, DownloadState::Waiting, &Download::state);
    if (waiting == downloads.end()) {
        return std::nullopt;
    }
    return waiting->song;
}

const Download* DownloadQueue::find(const std::string& videoId) const {
    const auto found = std::ranges::find_if(downloads, [&](const Download& download) { return download.song.videoId == videoId; });
    if (found == downloads.end()) {
        return nullptr;
    }
    return &*found;
}

void DownloadQueue::started(const std::string& videoId) {
    setState(videoId, DownloadState::Downloading);
}

void DownloadQueue::interrupted(const std::string& videoId) {
    setState(videoId, DownloadState::Waiting);
}

void DownloadQueue::failed(const std::string& videoId, const std::string& reason) {
    setState(videoId, DownloadState::Failed, reason);
}

void DownloadQueue::setState(const std::string& videoId, DownloadState state, const std::string& failure) {
    for (Download& download : downloads) {
        if (download.song.videoId == videoId) {
            download.state = state;
            download.failure = failure;
        }
    }
}

}
