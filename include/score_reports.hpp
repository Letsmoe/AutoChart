#pragma once

#include "android_http_client.hpp"
#include "autochart/account_site.hpp"
#include "autochart/play_recording.hpp"
#include "autochart/play_sync.hpp"
#include "job_runner.hpp"
#include "paths.hpp"

#include <string>

namespace autochart {

// Brings finished plays to the leaderboards of the site, for players who agreed to that there. Without their
// consent no play is recorded, kept or sent. Main thread only.
class ScoreReports {
public:
    static ScoreReports& instance();

    // As the site said the last time it was asked.
    bool takesPart() const;
    // Kept until the site has it.
    void add(const PlayRecording& recording);
    // Whether the player is on the leaderboards. Empty until the site answered.
    std::string statusText() const;

    // Deletes everything that was not sent, for another account.
    void forget();
    // Asks the site whether the player takes part, and sends what waits.
    void start();
    void resume();
    void pause();

private:
    ScoreReports();

    void finish(const std::string& token, const PlaySyncResult& result, JobOutcome outcome);
    void startLater();
    void setTakesPart(bool isNowTakingPart);

    AndroidHttpClient client;
    AccountSite site{client};
    WaitingPlays plays{paths::waitingPlayDirectory};
    JobRunner runner;

    bool isTakingPart = false;
    bool isAnswered = false;
    bool isExcluded = false;
    bool isPaused = true;
    // Whether the next start is scheduled.
    bool isStartAwaited = false;
};

}
