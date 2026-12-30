#pragma once

#include "autochart/chart.hpp"
#include "autochart/community_levels.hpp"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

// Plays levels one after the other, with a break before each.
namespace autochart {

struct RunEntry {
    std::string title;
    // Such as the workout's phase; may be empty.
    std::string note;
    std::filesystem::path folder;
    Difficulty difficulty = Difficulty::Easy;
    // Downloads the level if it is missing.
    std::optional<CommunityLevel> download;
};

enum class RunState {
    Idle,
    // The break before a level.
    Countdown,
    Paused,
    // The level is downloaded or loaded.
    Preparing,
    Playing,
    Finished,
};

enum class LevelEnd { Cleared, Failed, Quit };

struct PlayedLevel {
    LevelEnd end = LevelEnd::Quit;
    double seconds = 0;
    int notesHit = 0;
    int longestCombo = 0;
};

struct RunSummary {
    int levelsPlayed = 0;
    int levelsCleared = 0;
    double seconds = 0;
    int notesHit = 0;
    int longestCombo = 0;
    // Of the level with the longest combo.
    std::string comboTitle;
};

inline constexpr double runBreakSeconds = 15;

// What happens between the levels. Every way a level can end leads to a state with a way out: stop() always works.
class LevelRun {
public:
    void start(std::vector<RunEntry> levels);
    // Returns true once when the break is over and the next level has to be prepared.
    bool tick(double elapsedSeconds);
    void levelStarted();
    // After a quit level the run waits for the player.
    void levelEnded(const PlayedLevel& played);
    // Skips the next level and keeps the reason as the notice.
    void levelUnavailable(const std::string& reason);
    // A level that ended without a result.
    void levelLost();
    void skip();
    // Also gives up preparing a level.
    void pause();
    // Starts the break again.
    void resume();
    // Ends with the summary, or right away if nothing was played.
    void stop();
    void close();

    RunState state() const {
        return current;
    }
    bool isActive() const {
        return current != RunState::Idle;
    }
    const std::vector<RunEntry>& entries() const {
        return levels;
    }
    // Among the entries, of the next or running level. Their number after the last one.
    std::size_t position() const {
        return next;
    }
    // Null after the last one.
    const RunEntry* entry() const;
    int secondsLeft() const;
    double preparingSeconds() const {
        return waited;
    }
    // Changes whenever a preparation is given up, so that a late start can be told apart.
    int attempt() const {
        return attempts;
    }
    const RunSummary& summary() const {
        return played;
    }
    const std::string& notice() const {
        return message;
    }

private:
    void startBreak();
    void advance();

    std::vector<RunEntry> levels;
    std::size_t next = 0;
    RunState current = RunState::Idle;
    double breakLeft = 0;
    double waited = 0;
    int attempts = 0;
    RunSummary played;
    std::string message;
};

// Such as "3 of 4 levels cleared, 12 min, 2210 notes".
std::string summaryText(const RunSummary& summary);
// Empty without a combo.
std::string bestMomentText(const RunSummary& summary);

}
