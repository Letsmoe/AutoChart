#include "score_reports.hpp"

#include "account.hpp"
#include "autochart/community_levels.hpp"
#include "autochart/errors.hpp"
#include "main.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include <fstream>
#include <memory>

namespace autochart {
namespace {

// While the menus are open. The site hands out the tickets for the next plays with each answer.
constexpr float secondsBetweenStarts = 120;

struct SyncEnding {
    PlaySyncResult result;
    bool isUnlinked = false;
};

void runSync(AccountSite& site, const std::string& token, const WaitingPlays& plays, SyncEnding& ending,
             const CancellationToken& cancellation) {
    try {
        ending.result = syncPlays(site, token, plays, cancellation);
    } catch (const AccountUnlinked&) {
        ending.isUnlinked = true;
        throw;
    }
}

}

ScoreReports& ScoreReports::instance() {
    static ScoreReports reports;
    return reports;
}

ScoreReports::ScoreReports() {
    std::error_code failure;
    isTakingPart = std::filesystem::exists(paths::leaderboardConsent, failure);
}

bool ScoreReports::takesPart() const {
    return isTakingPart && Account::instance().isSignedIn();
}

void ScoreReports::setTakesPart(bool isNowTakingPart) {
    isTakingPart = isNowTakingPart;
    std::error_code failure;
    if (!isTakingPart) {
        std::filesystem::remove(paths::leaderboardConsent, failure);
        return;
    }
    std::ofstream(paths::leaderboardConsent) << "The player agreed on the site\n";
}

void ScoreReports::add(const PlayRecording& recording) {
    if (!takesPart()) {
        return;
    }
    logger.info("Keeping a play with {} frames and {} events for the site", recording.frames.size(), recording.events.size());
    plays.add(waitingPlay(recording));
}

std::string ScoreReports::statusText() const {
    if (isExcluded) {
        return "Excluded from leaderboards";
    }
    if (isTakingPart) {
        return "Your scores are on leaderboards";
    }
    if (isAnswered) {
        return "Leaderboards: " + siteName() + "/headset";
    }
    return "";
}

void ScoreReports::start() {
    const std::string token = Account::instance().token();
    if (isPaused || token.empty()) {
        return;
    }
    const auto ending = std::make_shared<SyncEnding>();
    runner.start(
        [this, ending, token](const CancellationToken& cancellation, const ProgressCallback&) {
            runSync(site, token, plays, *ending, cancellation);
            return std::string();
        },
        [this, ending, token](JobOutcome outcome, const std::string&) {
            if (ending->isUnlinked) {
                Account::instance().endLink(token);
            }
            finish(token, ending->result, outcome);
        });
}

void ScoreReports::finish(const std::string& token, const PlaySyncResult& result, JobOutcome outcome) {
    if (outcome == JobOutcome::Cancelled || token != Account::instance().token()) {
        start();
        return;
    }
    if (outcome == JobOutcome::Succeeded) {
        logger.info("Plays sent: {}, refused: {}, waiting: {}", result.sent, result.refused, result.waiting);
        isAnswered = true;
        isExcluded = result.ranking.isExcluded;
        setTakesPart(result.ranking.takesPart());
    }
    startLater();
}

void ScoreReports::startLater() {
    if (isStartAwaited) {
        return;
    }
    isStartAwaited = true;
    BSML::MainThreadScheduler::ScheduleAfterTime(secondsBetweenStarts, [this] {
        isStartAwaited = false;
        start();
    });
}

void ScoreReports::forget() {
    runner.cancel();
    plays.clear();
    isAnswered = false;
    isExcluded = false;
    setTakesPart(false);
}

void ScoreReports::resume() {
    const bool wasPaused = isPaused;
    isPaused = false;
    if (wasPaused) {
        start();
    }
}

void ScoreReports::pause() {
    isPaused = true;
    runner.cancel();
}

}
