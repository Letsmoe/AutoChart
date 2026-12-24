#pragma once

#include "android_http_client.hpp"
#include "autochart/online_songs.hpp"
#include "job_runner.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

namespace autochart {

// Plays a part of a song in place of the menu music while the mod's menu is open. Main thread only.
class SongPreview {
public:
    static SongPreview& instance();

    void play(const std::filesystem::path& song);
    // Downloads the song first.
    void play(const OnlineSong& song);
    void stop();
    // Lets a preview that plays already go on.
    void stopLoading();

    // Why the song is not heard; empty once it plays.
    std::string message() const;

    // Where a song that was listened to is kept until the game restarts.
    std::filesystem::path downloadPath(const OnlineSong& song) const;

    // Called when loading ended.
    std::function<void()> onChanged;

private:
    struct Request {
        std::filesystem::path file;
        // Set if the file may have to be downloaded.
        std::optional<OnlineSong> onlineSong;
    };

    struct Sound {
        int sampleRate = 0;
        std::vector<float> samples;
    };

    SongPreview();

    void start(const Request& request);
    void continueLoading();
    Sound load(const Request& request, const CancellationToken& cancellation);
    void finish(const Request& request, const Sound& sound, JobOutcome outcome, const std::string& text);
    void stopWithMenu();

    AndroidHttpClient client;
    YouTubeMusic youTube{client};
    JobRunner loader;
    // Until it plays or fails.
    std::optional<Request> wanted;
    std::string failure;
    bool stopsWithMenu = false;
};

}
