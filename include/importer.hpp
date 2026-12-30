#pragma once

#include "autochart/generation_text.hpp"
#include "autochart/import_queue.hpp"
#include "job_runner.hpp"

#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

// Turns every song on the headset into a level, one after the other, while no level is played.
// Main thread only.
class Importer {
public:
    static Importer& instance();

    // Looks for songs again and loads finished levels into the game.
    void rescan();
    void resume();
    void pause();
    // Starts the next import unless paused or something else runs.
    void continueQueue();

    // Loads a level into the game that something else put into its folder.
    void loadAddedLevel();
    void importNow(const std::filesystem::path& song);
    void skipCurrent();
    // Remembered across game starts. Takes effect once a running import has stopped.
    void setSettings(const LevelSettings& settings);

    const std::vector<ImportEntry>& entries() const {
        return queue.entries();
    }
    std::filesystem::path levelFolder(const std::filesystem::path& song) const {
        return queue.levelFolder(song);
    }
    // The difficulty of the levels that entries() tells about.
    Difficulty difficulty() const {
        return queue.settings().difficulty;
    }
    // A level from the account may not have the chosen one.
    Difficulty difficulty(const ImportEntry& entry) const;
    // What the player chose last; a running import may still use other settings.
    const LevelSettings& chosenSettings() const {
        return wantedSettings;
    }
    bool isImporting() const;
    // From the player's request until the game has loaded the level, or while the queue makes it on its own.
    bool isGenerating(const std::filesystem::path& song) const;
    // Since the player's request, else since the import started.
    double generatingSeconds(const std::filesystem::path& song) const;
    // Of a level that was made since the game started.
    std::optional<GenerationSummary> summary(const std::filesystem::path& song) const;
    // Why no song is being imported; empty if nothing is in the way.
    std::string obstacle() const;

    // Called when a song's state changed.
    std::function<void()> onChanged;

private:
    using Clock = std::chrono::steady_clock;

    struct FinishedLevel {
        std::filesystem::path song;
        std::filesystem::path folder;
        Clock::time_point started;
        std::size_t noteCount = 0;
    };

    Importer();

    bool isAwaited(const std::filesystem::path& song) const;
    void awaitLoading(const FinishedLevel& level);

    void findNewSongs();
    void findAccountLevels();
    bool findObstacle(bool isRequested);
    void waitToCoolDown();
    void finish(const FinishedLevel& level, JobOutcome outcome, const std::string& text);
    void applyOutcome(const std::filesystem::path& song, JobOutcome outcome, const std::string& text);
    void stopWaitingFor(const std::filesystem::path& song);
    void loadWhileInMenu();
    void loadFinishedLevels();
    void notify();

    std::filesystem::path levelsRoot;
    ImportQueue queue;
    LevelSettings wantedSettings;
    // Empty unless the player waits for the requested song.
    std::optional<Clock::time_point> requestedAt;
    Clock::time_point startedAt;
    // The song whose level the game is loading.
    std::filesystem::path loadingSong;
    Clock::time_point loadingSongStartedAt;
    // By level folder.
    std::map<std::filesystem::path, GenerationSummary> summaries;
    bool isPaused = false;
    // Since the settings changed: the queue goes on by itself after the next request or the next played level.
    bool isChoosing = false;
    bool isSkipping = false;
    bool isCoolingDown = false;
    bool storageIsLow = false;
    bool hasUnloadedLevels = false;
};

}
