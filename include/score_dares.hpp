#pragma once

#include "android_http_client.hpp"
#include "autochart/community_levels.hpp"
#include "job_runner.hpp"

#include <functional>
#include <optional>
#include <string>

namespace autochart {

// The links that dare others to beat a play: the one that was sent to this headset on the site, and the making of
// one for the player's own. Asks the site for nothing without an account. Main thread only.
class ScoreDares {
public:
    static ScoreDares& instance();

    // A dare the player has not been shown yet. It counts as shown from now on.
    std::optional<SentDare> takeSent();

    void makeLink(const std::string& playId);
    bool isMakingLink() const {
        return isLinkWanted;
    }
    // As it is typed; empty until it is made.
    const std::string& linkAddress() const {
        return madeAddress;
    }
    // Empty unless making the link failed.
    const std::string& linkFailure() const {
        return failedLink;
    }
    void forgetLink();

    void resume();
    void pause();

    std::function<void()> onSent;
    std::function<void()> onLinkChanged;

private:
    ScoreDares() = default;

    void askForSent();
    void finishAsking(const std::optional<SentDare>& sent, JobOutcome outcome);
    void askLater();
    void finishLink(const std::string& playId, const std::string& address, JobOutcome outcome, const std::string& text);

    // One each, because a client sends one request at a time.
    AndroidHttpClient sentClient;
    AndroidHttpClient linkClient;
    CommunitySite sentSite{sentClient};
    CommunitySite linkSite{linkClient};
    JobRunner sentRunner;
    JobRunner linkRunner;

    std::optional<SentDare> waiting;
    std::string madeAddress;
    std::string failedLink;
    // The play whose link is asked for.
    std::string linkedPlayId;
    bool isLinkWanted = false;
    bool isPaused = true;
    // Whether the next question is scheduled.
    bool isAskAwaited = false;
};

}
