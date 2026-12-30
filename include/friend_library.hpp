#pragma once

#include "android_http_client.hpp"
#include "autochart/friends.hpp"
#include "site_question.hpp"

#include <chrono>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

// The friends of the linked account, as far as the friends page needs them. Asks the site for nothing before the
// page is opened. Main thread only.
class FriendLibrary {
public:
    static FriendLibrary& instance();

    // Asks for the friends and requests again, unless that happened a short time ago.
    void refresh();
    // Empty until the site answered; also empty inside for a site without friends.
    const std::optional<std::optional<FriendList>>& list() const {
        return lister.answer();
    }
    bool isListing() const {
        return lister.isOpen();
    }
    const std::string& listFailure() const {
        return lister.failure();
    }

    void openFriend(const std::string& friendId);
    // Of the opened friend; empty until the site answered.
    const std::optional<FriendPlays>& plays() const {
        return playLoader.answer();
    }
    bool isLoadingPlays() const {
        return playLoader.isOpen();
    }
    const std::string& playsFailure() const {
        return playLoader.failure();
    }

    // Once the name has not changed for a moment: the keyboard reports every letter.
    void search(const std::string& name);
    const std::string& searchedName() const {
        return wantedName;
    }
    std::vector<FoundPlayer> found() const;
    bool isSearching() const;
    const std::string& searchFailure() const {
        return finder.failure();
    }

    // Does nothing while another action is sent.
    void act(const std::string& playerId, FriendAction action);
    bool isActing() const {
        return actor.isOpen();
    }
    const std::string& actionFailure() const {
        return actor.failure();
    }

    void resume();
    void pause();

    // Called when anything above changed.
    std::function<void()> onChanged;

private:
    using Clock = std::chrono::steady_clock;

    FriendLibrary();

    // Drops what belongs to another account. False without one.
    bool followAccount();
    void askList();
    void askPlayers();
    void finishAction();
    void notify();

    AndroidHttpClient client;
    FriendSite site{client};
    SiteQuestion<std::optional<FriendList>> lister;
    SiteQuestion<FriendPlays> playLoader;
    SiteQuestion<std::vector<FoundPlayer>> finder;
    SiteQuestion<Relation> actor;

    std::string accountToken;
    std::optional<Clock::time_point> listedAt;
    std::string openedId;
    std::string wantedName;
    // The name that the finder was last asked for.
    std::string askedName;
};

}
