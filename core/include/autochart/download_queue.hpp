#pragma once

#include "autochart/online_songs.hpp"

#include <optional>
#include <string>
#include <vector>

namespace autochart {

enum class DownloadState { Waiting, Downloading, Failed };

struct Download {
    OnlineSong song;
    DownloadState state = DownloadState::Waiting;
    // Why the download failed.
    std::string failure;
};

// The songs the player asked for, until they are stored. Not thread-safe.
class DownloadQueue {
public:
    // Adds the song at the end. One that failed waits again.
    void request(const OnlineSong& song);
    void remove(const std::string& videoId);

    // The first one that waits.
    std::optional<OnlineSong> next() const;
    // Null if nobody asked for the song.
    const Download* find(const std::string& videoId) const;

    // These do nothing for a song that was removed meanwhile.
    void started(const std::string& videoId);
    void interrupted(const std::string& videoId);
    void failed(const std::string& videoId, const std::string& reason);

private:
    void setState(const std::string& videoId, DownloadState state, const std::string& failure = "");

    std::vector<Download> downloads;
};

}
