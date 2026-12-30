#include "ghost_race.hpp"

#include "account.hpp"
#include "main.hpp"
#include "paths.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include <utility>

namespace autochart {
namespace {

// The level starts without a ghost when the replay is not there by then.
constexpr float secondsToWait = 8;

bool fits(const PlayRecording& recording, const std::string& levelHash, Difficulty difficulty) {
    return recording.levelHash == levelHash && recording.characteristic == "Standard" && recording.difficulty == difficultyName(difficulty);
}

}

GhostRace& GhostRace::instance() {
    static GhostRace race;
    return race;
}

void GhostRace::loadChoices(const CommunityLevel& level, Difficulty difficulty) {
    choiceNumber++;
    wantedChoices = Wanted{.level = level, .difficulty = difficulty};
    isChoiceWanted = true;
    loadedChoices.reset();
    lastFailure.clear();
    choiceRunner.cancel();
    startChoices();
}

// A request that still runs calls this again when it ends.
void GhostRace::startChoices() {
    if (isPaused || !isChoiceWanted) {
        return;
    }
    const auto choices = std::make_shared<RaceChoices>();
    choiceRunner.start(
        [this, choices, wanted = *wantedChoices, token = Account::instance().token()](const CancellationToken& cancellation,
                                                                                      const ProgressCallback&) {
            *choices = choiceSite.raceChoices(wanted.level, wanted.difficulty, token, cancellation);
            return std::string();
        },
        [this, choices, number = choiceNumber](JobOutcome outcome, const std::string& text) {
            finishChoices(number, *choices, outcome, text);
        });
}

void GhostRace::finishChoices(int number, const RaceChoices& choices, JobOutcome outcome, const std::string& text) {
    if (number != choiceNumber || outcome == JobOutcome::Cancelled) {
        startChoices();
        return;
    }
    isChoiceWanted = false;
    if (outcome == JobOutcome::Failed) {
        lastFailure = text;
    }
    if (outcome == JobOutcome::Succeeded) {
        loadedChoices = choices;
    }
    notify();
}

void GhostRace::choose(const CommunityLevel& level, Difficulty difficulty, const RaceOpponent& opponent) {
    chosen = Choice{.levelHash = level.archiveSha256, .difficulty = difficulty, .opponent = opponent, .replay = nullptr};
    requestReplay();
    notify();
}

void GhostRace::switchOff() {
    chosen.reset();
    replayNumber++;
    isReplayWanted = false;
    replayRunner.cancel();
    lastFailure.clear();
    notify();
}

const RaceOpponent* GhostRace::opponentOn(const std::string& levelHash, Difficulty difficulty) const {
    if (!chosen || chosen->levelHash != levelHash || chosen->difficulty != difficulty) {
        return nullptr;
    }
    return &chosen->opponent;
}

void GhostRace::requestReplay() {
    chosen->replay.reset();
    replayNumber++;
    isReplayWanted = true;
    lastFailure.clear();
    replayRunner.cancel();
    startReplay();
}

// A dare's play may not be on the leaderboard any more, so it comes through its link.
PlayRecording GhostRace::fetchReplay(const RaceOpponent& opponent, const std::string& token, const CancellationToken& cancellation) {
    if (opponent.linkCode.empty()) {
        return replaySite.replay(opponent.playId, token, cancellation);
    }
    return replaySite.dareReplay(opponent.linkCode, token, cancellation);
}

void GhostRace::startReplay() {
    if (isPaused || !isReplayWanted) {
        return;
    }
    const auto download = std::make_shared<Download>();
    replayRunner.start(
        [this, download, opponent = chosen->opponent, token = Account::instance().token()](const CancellationToken& cancellation,
                                                                                           const ProgressCallback&) {
            try {
                download->recording = fetchReplay(opponent, token, cancellation);
            } catch (const ReplayGone&) {
                download->isGone = true;
                throw;
            }
            return std::string();
        },
        [this, download, number = replayNumber](JobOutcome outcome, const std::string& text) {
            finishReplay(number, download, outcome, text);
        });
}

void GhostRace::finishReplay(int number, const std::shared_ptr<Download>& download, JobOutcome outcome, const std::string& text) {
    if (number != replayNumber || outcome == JobOutcome::Cancelled) {
        startReplay();
        return;
    }
    isReplayWanted = false;
    if (outcome == JobOutcome::Succeeded) {
        takeReplay(download);
    }
    if (outcome == JobOutcome::Failed) {
        lastFailure = text;
        // Before a level a failure may pass; while choosing it means that there is nobody to race.
        if (download->isGone || !waitingStart) {
            chosen.reset();
        }
    }
    startWaiting();
    notify();
}

void GhostRace::takeReplay(const std::shared_ptr<Download>& download) {
    if (!fits(download->recording, chosen->levelHash, chosen->difficulty)) {
        lastFailure = "The replay is of another level";
        chosen.reset();
        return;
    }
    chosen->replay = std::shared_ptr<const PlayRecording>(download, &download->recording);
}

void GhostRace::prepare(const std::string& levelHash, Difficulty difficulty, std::function<void()> start) {
    if (!opponentOn(levelHash, difficulty)) {
        start();
        return;
    }
    if (waitingStart) {
        return;
    }
    waitingStart = std::move(start);
    requestReplay();
    BSML::MainThreadScheduler::ScheduleAfterTime(secondsToWait, [this, number = replayNumber] { giveUpWaiting(number); });
}

void GhostRace::giveUpWaiting(int number) {
    if (number != replayNumber || !waitingStart) {
        return;
    }
    logger.info("The replay took too long; no ghost");
    isReplayWanted = false;
    replayRunner.cancel();
    startWaiting();
}

void GhostRace::startWaiting() {
    const std::function<void()> start = std::exchange(waitingStart, nullptr);
    if (start) {
        start();
    }
}

std::optional<GhostReplay> GhostRace::replayFor(const std::string& levelHash, const std::string& difficulty) const {
    if (!chosen || !chosen->replay || chosen->levelHash != levelHash || difficultyName(chosen->difficulty) != difficulty) {
        return std::nullopt;
    }
    return GhostReplay{.playerName = chosen->opponent.playerName, .recording = chosen->replay};
}

void GhostRace::resume() {
    isPaused = false;
    startChoices();
    startReplay();
}

// A level is starting, so nothing may wait for a download any more.
void GhostRace::pause() {
    isPaused = true;
    waitingStart = nullptr;
    choiceRunner.cancel();
    replayRunner.cancel();
}

void GhostRace::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
