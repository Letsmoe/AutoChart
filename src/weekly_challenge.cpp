#include "weekly_challenge.hpp"

#include "account.hpp"
#include "autochart/errors.hpp"
#include "community_library.hpp"
#include "main.hpp"

#include <algorithm>
#include <memory>
#include <vector>

namespace autochart {
namespace {

constexpr std::chrono::minutes answerLifetime{5};
constexpr std::chrono::minutes failureLifetime{1};

}

WeeklyChallenge& WeeklyChallenge::instance() {
    static WeeklyChallenge challenge;
    return challenge;
}

void WeeklyChallenge::refresh() {
    const std::string token = Account::instance().token();
    const bool isFresh = freshUntil && Clock::now() < *freshUntil && token == askedToken;
    if (isWanted || isFresh) {
        return;
    }
    askedToken = token;
    ballot.reset();
    isWanted = true;
    load();
}

// Without a ballot there is only nothing to vote with.
WeeklyChallenge::Answer WeeklyChallenge::ask(ChallengeSite& site, const std::string& token, const CancellationToken& cancellation) {
    Answer answer{.challenge = site.current(cancellation), .ballot = std::nullopt};
    const bool isVoting = answer.challenge && answer.challenge->phase == ChallengePhase::Voting;
    if (!isVoting || token.empty()) {
        return answer;
    }
    try {
        answer.ballot = site.ballot(token, cancellation);
    } catch (const UserError& failure) {
        logger.info("No ballot: {}", failure.what());
    }
    return answer;
}

// A request that still runs calls this again when it ends.
void WeeklyChallenge::load() {
    if (isPaused || !isWanted) {
        return;
    }
    const auto answer = std::make_shared<Answer>();
    loader.start(
        [this, answer, token = askedToken](const CancellationToken& cancellation, const ProgressCallback&) {
            *answer = ask(site, token, cancellation);
            return std::string();
        },
        [this, answer](JobOutcome outcome, const std::string&) { finishLoad(*answer, outcome); });
}

// A failure leaves the answer empty, which hides the challenge.
void WeeklyChallenge::finishLoad(const Answer& answer, JobOutcome outcome) {
    if (outcome == JobOutcome::Cancelled) {
        load();
        return;
    }
    isWanted = false;
    std::chrono::minutes lifetime = answerLifetime;
    if (outcome == JobOutcome::Failed) {
        lifetime = failureLifetime;
    }
    freshUntil = Clock::now() + lifetime;
    loaded = answer.challenge;
    ballot = answer.ballot;
    adoptEntries();
    notify();
}

void WeeklyChallenge::adoptEntries() {
    if (!loaded) {
        return;
    }
    for (const ChallengeEntry& entry : loaded->entries) {
        CommunityLibrary::instance().rememberIfInstalled(entry.level);
    }
}

const ChallengeEntry* WeeklyChallenge::entry(const std::string& levelId) const {
    if (!loaded) {
        return nullptr;
    }
    const auto found = std::ranges::find_if(loaded->entries, [&](const ChallengeEntry& other) { return other.level.id == levelId; });
    if (found == loaded->entries.end()) {
        return nullptr;
    }
    return &*found;
}

bool WeeklyChallenge::isBallotCurrent() const {
    return ballot && askedToken == Account::instance().token();
}

bool WeeklyChallenge::canVoteFor(const std::string& levelId) const {
    const bool isVoting = loaded && loaded->phase == ChallengePhase::Voting;
    return isVoting && isBallotCurrent() && entry(levelId) && ballot->ownLevelId != levelId;
}

bool WeeklyChallenge::isVotedFor(const std::string& levelId) const {
    return isBallotCurrent() && ballot->vote == levelId;
}

void WeeklyChallenge::vote(const std::string& levelId, const std::function<void(const std::string& refusal)>& onRefused) {
    if (!canVoteFor(levelId) || isVotedFor(levelId)) {
        return;
    }
    const auto voted = std::make_shared<std::string>();
    voter.start(
        [this, voted, levelId, token = askedToken](const CancellationToken& cancellation, const ProgressCallback&) {
            *voted = site.vote(token, levelId, cancellation);
            return std::string();
        },
        [this, voted, onRefused](JobOutcome outcome, const std::string& text) {
            if (outcome == JobOutcome::Failed) {
                onRefused(text);
            }
            finishVote(*voted, outcome);
        });
}

void WeeklyChallenge::finishVote(const std::string& voted, JobOutcome outcome) {
    if (outcome == JobOutcome::Succeeded && ballot) {
        ballot->vote = voted;
    }
    // The vote may or may not have arrived.
    if (outcome == JobOutcome::Cancelled) {
        freshUntil.reset();
    }
    notify();
}

void WeeklyChallenge::resume() {
    isPaused = false;
    load();
}

void WeeklyChallenge::pause() {
    isPaused = true;
    loader.cancel();
    voter.cancel();
}

void WeeklyChallenge::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
