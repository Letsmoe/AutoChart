#include "score_dares.hpp"

#include "account.hpp"
#include "paths.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include <fstream>
#include <memory>
#include <utility>

namespace autochart {
namespace {

// While the menus are open, so that a level sent from a phone comes soon.
constexpr float secondsBetweenQuestions = 30;

std::string shownKey(const SentDare& sent) {
    return sent.opponent.linkCode + " " + sent.sentAt;
}

std::string lastShown() {
    std::ifstream file(paths::shownDare);
    std::string line;
    std::getline(file, line);
    return line;
}

}

ScoreDares& ScoreDares::instance() {
    static ScoreDares dares;
    return dares;
}

std::optional<SentDare> ScoreDares::takeSent() {
    std::optional<SentDare> sent = std::exchange(waiting, std::nullopt);
    if (sent) {
        std::ofstream(paths::shownDare) << shownKey(*sent) << '\n';
    }
    return sent;
}

void ScoreDares::askForSent() {
    const std::string token = Account::instance().token();
    if (isPaused) {
        return;
    }
    if (token.empty()) {
        askLater();
        return;
    }
    const auto sent = std::make_shared<std::optional<SentDare>>();
    sentRunner.start(
        [this, sent, token](const CancellationToken& cancellation, const ProgressCallback&) {
            *sent = sentSite.sentDare(token, cancellation);
            return std::string();
        },
        [this, sent](JobOutcome outcome, const std::string&) { finishAsking(*sent, outcome); });
}

void ScoreDares::finishAsking(const std::optional<SentDare>& sent, JobOutcome outcome) {
    askLater();
    if (outcome != JobOutcome::Succeeded || !sent || shownKey(*sent) == lastShown()) {
        return;
    }
    waiting = sent;
    if (onSent) {
        onSent();
    }
}

void ScoreDares::askLater() {
    if (isAskAwaited) {
        return;
    }
    isAskAwaited = true;
    BSML::MainThreadScheduler::ScheduleAfterTime(secondsBetweenQuestions, [this] {
        isAskAwaited = false;
        askForSent();
    });
}

void ScoreDares::makeLink(const std::string& playId) {
    forgetLink();
    linkedPlayId = playId;
    const auto address = std::make_shared<std::string>();
    isLinkWanted = linkRunner.start(
        [this, address, playId, token = Account::instance().token()](const CancellationToken& cancellation, const ProgressCallback&) {
            *address = linkSite.makeScoreLink(playId, token, cancellation);
            return std::string();
        },
        [this, address, playId](JobOutcome outcome, const std::string& text) { finishLink(playId, *address, outcome, text); });
    if (!isLinkWanted) {
        failedLink = "Try again in a moment";
    }
}

void ScoreDares::finishLink(const std::string& playId, const std::string& address, JobOutcome outcome, const std::string& text) {
    if (playId != linkedPlayId) {
        return;
    }
    isLinkWanted = false;
    if (outcome == JobOutcome::Failed) {
        failedLink = text;
    }
    if (outcome == JobOutcome::Succeeded) {
        madeAddress = address;
    }
    if (onLinkChanged) {
        onLinkChanged();
    }
}

void ScoreDares::forgetLink() {
    linkedPlayId.clear();
    madeAddress.clear();
    failedLink.clear();
    isLinkWanted = false;
}

void ScoreDares::resume() {
    const bool wasPaused = isPaused;
    isPaused = false;
    if (wasPaused) {
        askForSent();
    }
}

void ScoreDares::pause() {
    isPaused = true;
    sentRunner.cancel();
    linkRunner.cancel();
    forgetLink();
}

}
