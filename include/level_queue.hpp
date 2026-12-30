#pragma once

#include "autochart/level_run.hpp"
#include "level_player.hpp"

#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace autochart {

// Plays a workout or a playlist: downloads and starts one level after the other, with a break before each. The
// break only runs while the mod's menu is open and the headset is worn. Main thread only.
class LevelQueue {
public:
    static LevelQueue& instance();

    void start(const std::string& title, std::vector<RunEntry> entries);
    const LevelRun& run() const {
        return levelRun;
    }
    const std::string& title() const {
        return runTitle;
    }
    // What the next level is waited for.
    std::string waitingText() const;

    // Every frame while the menu is open.
    void tick();

    void skip();
    void pause();
    void resume();
    // For a level that is over without the game having said so.
    void goOn();
    void stop();
    void close();

    // Called when the run is in another state or at another level.
    std::function<void()> onChanged;

private:
    // Also counts the time the headset sleeps, which the steady clock does not.
    using Clock = std::chrono::system_clock;
    // Which state and level a run is at.
    using Standing = std::pair<RunState, std::size_t>;

    Standing standing() const;
    void watchPresence();
    void continuePreparing();
    bool waitsForDownload(const RunEntry& entry);
    void startEntry(const RunEntry& entry);
    LevelListener listenerFor(int attempt);
    void levelEnded(int attempt, const PlayedLevel& played);
    void levelNotStarted(int attempt, const std::string& reason);
    void downloadMissing();
    void download(const CommunityLevel& level);
    void cancelDownloads();
    void notifyIfChanged();

    LevelRun levelRun;
    std::vector<CommunityLevel> ownDownloads;
    std::string runTitle;
    Standing notified{RunState::Idle, 0};
    Standing lastTicked{RunState::Idle, 0};
    Clock::time_point lastTickAt;
    bool wasWorn = false;
    // The attempt that the game was asked to start, and how long it had been waited then.
    int requestedAttempt = -1;
    double requestedAfterSeconds = 0;
    // The attempt that already downloaded its level again.
    int retriedAttempt = -1;
};

}
