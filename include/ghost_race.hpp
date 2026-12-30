#pragma once

#include "android_http_client.hpp"
#include "autochart/community_levels.hpp"
#include "job_runner.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace autochart {

struct GhostReplay {
    std::string playerName;
    std::shared_ptr<const PlayRecording> recording;
};

// Whom the player races, and the replay for it. Kept in memory only, until the game is closed. Main thread only.
class GhostRace {
public:
    static GhostRace& instance();

    // Asks the site whom the player may race.
    void loadChoices(const CommunityLevel& level, Difficulty difficulty);
    // Empty until they are loaded.
    const std::optional<RaceChoices>& choices() const {
        return loadedChoices;
    }

    void choose(const CommunityLevel& level, Difficulty difficulty, const RaceOpponent& opponent);
    void switchOff();
    // Null if nobody is raced on this difficulty.
    const RaceOpponent* opponentOn(const std::string& levelHash, Difficulty difficulty) const;
    bool isLoading() const {
        return isChoiceWanted || isReplayWanted;
    }
    // Empty unless the last request failed.
    const std::string& failure() const {
        return lastFailure;
    }

    // Downloads the chosen replay anew and then calls start once, also when that fails or takes too long.
    void prepare(const std::string& levelHash, Difficulty difficulty, std::function<void()> start);
    // Empty if the level with this difficulty is not raced.
    std::optional<GhostReplay> replayFor(const std::string& levelHash, const std::string& difficulty) const;

    void resume();
    void pause();

    // Called when anything above changed.
    std::function<void()> onChanged;

private:
    struct Choice {
        std::string levelHash;
        Difficulty difficulty = Difficulty::Expert;
        RaceOpponent opponent;
        // Null until it is downloaded.
        std::shared_ptr<const PlayRecording> replay;
    };

    struct Wanted {
        CommunityLevel level;
        Difficulty difficulty = Difficulty::Expert;
    };

    struct Download {
        PlayRecording recording;
        bool isGone = false;
    };

    GhostRace() = default;

    void startChoices();
    void finishChoices(int number, const RaceChoices& choices, JobOutcome outcome, const std::string& text);
    void requestReplay();
    void startReplay();
    PlayRecording fetchReplay(const RaceOpponent& opponent, const std::string& token, const CancellationToken& cancellation);
    void finishReplay(int number, const std::shared_ptr<Download>& download, JobOutcome outcome, const std::string& text);
    void takeReplay(const std::shared_ptr<Download>& download);
    void giveUpWaiting(int number);
    void startWaiting();
    void notify();

    // One each, because a client sends one request at a time.
    AndroidHttpClient choiceClient;
    AndroidHttpClient replayClient;
    CommunitySite choiceSite{choiceClient};
    CommunitySite replaySite{replayClient};
    JobRunner choiceRunner;
    JobRunner replayRunner;

    std::optional<Wanted> wantedChoices;
    int choiceNumber = 0;
    bool isChoiceWanted = false;
    std::optional<RaceChoices> loadedChoices;

    std::optional<Choice> chosen;
    int replayNumber = 0;
    bool isReplayWanted = false;
    std::function<void()> waitingStart;

    std::string lastFailure;
    bool isPaused = false;
};

}
