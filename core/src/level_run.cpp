#include "autochart/level_run.hpp"

#include <algorithm>
#include <cmath>

namespace autochart {

void LevelRun::start(std::vector<RunEntry> newLevels) {
    levels = std::move(newLevels);
    next = 0;
    played = {};
    message.clear();
    attempts++;
    if (levels.empty()) {
        current = RunState::Idle;
        return;
    }
    startBreak();
}

bool LevelRun::tick(double elapsedSeconds) {
    if (current == RunState::Preparing) {
        waited += elapsedSeconds;
    }
    if (current != RunState::Countdown) {
        return false;
    }
    breakLeft -= elapsedSeconds;
    if (breakLeft > 0) {
        return false;
    }
    current = RunState::Preparing;
    waited = 0;
    return true;
}

void LevelRun::levelStarted() {
    if (current != RunState::Preparing) {
        return;
    }
    current = RunState::Playing;
    message.clear();
}

void LevelRun::levelEnded(const PlayedLevel& level) {
    if (current != RunState::Playing) {
        return;
    }
    played.seconds += level.seconds;
    played.notesHit += level.notesHit;
    if (level.longestCombo > played.longestCombo) {
        played.longestCombo = level.longestCombo;
        played.comboTitle = levels[next].title;
    }
    played.levelsPlayed++;
    if (level.end == LevelEnd::Cleared) {
        played.levelsCleared++;
    }
    advance();
    if (level.end == LevelEnd::Quit && current == RunState::Countdown) {
        current = RunState::Paused;
    }
}

void LevelRun::levelUnavailable(const std::string& reason) {
    if (current != RunState::Preparing) {
        return;
    }
    message = "Skipped " + levels[next].title + ": " + reason;
    attempts++;
    advance();
}

void LevelRun::levelLost() {
    if (current != RunState::Playing) {
        return;
    }
    advance();
    pause();
}

void LevelRun::skip() {
    if (current != RunState::Countdown && current != RunState::Paused && current != RunState::Preparing) {
        return;
    }
    const bool wasPaused = current == RunState::Paused;
    message.clear();
    attempts++;
    advance();
    if (wasPaused && current == RunState::Countdown) {
        current = RunState::Paused;
    }
}

void LevelRun::pause() {
    if (current != RunState::Countdown && current != RunState::Preparing) {
        return;
    }
    attempts++;
    current = RunState::Paused;
}

void LevelRun::resume() {
    if (current == RunState::Paused) {
        startBreak();
    }
}

void LevelRun::stop() {
    if (current == RunState::Idle) {
        return;
    }
    attempts++;
    current = RunState::Finished;
    if (played.seconds <= 0) {
        current = RunState::Idle;
    }
}

void LevelRun::close() {
    attempts++;
    current = RunState::Idle;
}

const RunEntry* LevelRun::entry() const {
    if (next >= levels.size()) {
        return nullptr;
    }
    return &levels[next];
}

int LevelRun::secondsLeft() const {
    return static_cast<int>(std::ceil(std::max(0.0, breakLeft)));
}

void LevelRun::startBreak() {
    current = RunState::Countdown;
    breakLeft = runBreakSeconds;
}

void LevelRun::advance() {
    next++;
    if (next >= levels.size()) {
        current = RunState::Finished;
        return;
    }
    startBreak();
}

std::string summaryText(const RunSummary& summary) {
    if (summary.levelsPlayed == 0) {
        return "No level was played";
    }
    std::string levels = " levels cleared, ";
    if (summary.levelsPlayed == 1) {
        levels = " level cleared, ";
    }
    return std::to_string(summary.levelsCleared) + " of " + std::to_string(summary.levelsPlayed) + levels +
           std::to_string(std::lround(summary.seconds / 60)) + " min, " + std::to_string(summary.notesHit) + " notes";
}

std::string bestMomentText(const RunSummary& summary) {
    if (summary.longestCombo <= 0) {
        return "";
    }
    return "Best moment: " + std::to_string(summary.longestCombo) + " notes in a row in " + summary.comboTitle;
}

}
