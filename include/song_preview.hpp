#pragma once

#include "job_runner.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

// Plays a part of a song in place of the menu music while the mod's menu is open. Main thread only.
class SongPreview {
public:
    static SongPreview& instance();

    void play(const std::filesystem::path& song);
    void stop();

private:
    struct Sound {
        int sampleRate = 0;
        std::vector<float> samples;
    };

    SongPreview() = default;

    void continueLoading();
    static Sound load(const std::filesystem::path& song, const CancellationToken& cancellation);
    void finish(const std::filesystem::path& song, const Sound& sound, JobOutcome outcome, const std::string& text);
    void stopWithMenu();

    JobRunner loader;
    // Until it plays or fails.
    std::optional<std::filesystem::path> wanted;
    bool stopsWithMenu = false;
};

}
