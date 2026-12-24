#pragma once

#include "autochart/import_queue.hpp"
#include "job_runner.hpp"

#include <filesystem>
#include <functional>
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

    // Takes over a new song file and imports it after the running import.
    void addSong(const std::filesystem::path& song);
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
    // What the player chose last; a running import may still use other settings.
    const LevelSettings& chosenSettings() const {
        return wantedSettings;
    }
    bool isImporting() const;
    // Why no song is being imported; empty if nothing is in the way.
    std::string obstacle() const;

    // Called when a song's state changed.
    std::function<void()> onChanged;

private:
    Importer();

    void findNewSongs();
    bool findObstacle(bool isRequested);
    void waitToCoolDown();
    void finish(const std::filesystem::path& song, JobOutcome outcome, const std::string& text);
    void applyOutcome(const std::filesystem::path& song, JobOutcome outcome, const std::string& text);
    void loadFinishedLevels();
    void notify();

    std::filesystem::path levelsRoot;
    ImportQueue queue;
    LevelSettings wantedSettings;
    bool isPaused = false;
    bool isSkipping = false;
    bool isCoolingDown = false;
    bool storageIsLow = false;
    bool hasUnloadedLevels = false;
};

}
