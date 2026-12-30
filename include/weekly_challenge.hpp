#pragma once

#include "android_http_client.hpp"
#include "autochart/challenge.hpp"
#include "job_runner.hpp"

#include <chrono>
#include <functional>
#include <optional>
#include <string>

namespace autochart {

// The site's weekly challenge, and the player's vote if the headset is linked. Main thread only.
class WeeklyChallenge {
public:
    static WeeklyChallenge& instance();

    // Does nothing while the last answer is fresh and the account the same.
    void refresh();
    // Empty without a challenge, or if the site could not be asked.
    const std::optional<Challenge>& challenge() const {
        return loaded;
    }
    // Null if the level is no entry.
    const ChallengeEntry* entry(const std::string& levelId) const;

    bool canVoteFor(const std::string& levelId) const;
    bool isVotedFor(const std::string& levelId) const;
    void vote(const std::string& levelId, const std::function<void(const std::string& refusal)>& onRefused);

    void resume();
    void pause();

    // Called when the challenge or the vote changed.
    std::function<void()> onChanged;

private:
    using Clock = std::chrono::steady_clock;

    struct Answer {
        std::optional<Challenge> challenge;
        std::optional<ChallengeBallot> ballot;
    };

    WeeklyChallenge() = default;

    bool isBallotCurrent() const;
    void load();
    void finishLoad(const Answer& answer, JobOutcome outcome);
    void adoptEntries();
    void finishVote(const std::string& voted, JobOutcome outcome);
    void notify();
    static Answer ask(ChallengeSite& site, const std::string& token, const CancellationToken& cancellation);

    AndroidHttpClient client;
    ChallengeSite site{client};
    JobRunner loader;
    JobRunner voter;

    std::optional<Challenge> loaded;
    // Of the account with the token below.
    std::optional<ChallengeBallot> ballot;
    std::string askedToken;
    // Until it is answered or fails.
    bool isWanted = false;
    std::optional<Clock::time_point> freshUntil;
    bool isPaused = false;
};

}
