#pragma once

#include "autochart/community_levels.hpp"
#include "autochart/errors.hpp"
#include "autochart/http_client.hpp"

#include <optional>
#include <string>
#include <vector>

namespace autochart {

// A friend's place on a leaderboard.
struct FriendPlay {
    CommunityLevel level;
    Difficulty difficulty = Difficulty::Expert;
    // 0 to 1.
    double accuracy = 0;
    bool isBeingChecked = false;
    // The player's own best of the same difficulty.
    std::optional<double> ownAccuracy;
    bool beatsYou = false;
};

struct Friend {
    std::string id;
    std::string name;
    // The latest ones, newest first. Empty for friends who are not on the leaderboards.
    std::vector<FriendPlay> plays;
    int beatCount = 0;
};

struct FriendRequest {
    std::string id;
    std::string name;
};

struct FriendList {
    std::vector<Friend> friends;
    std::vector<FriendRequest> requests;
};

struct FriendPlays {
    std::vector<FriendPlay> latest;
    std::vector<FriendPlay> beatingYou;
};

enum class Relation { None, Sent, Received, Friends, Blocked };

struct FoundPlayer {
    std::string id;
    std::string name;
    Relation relation = Relation::None;
};

enum class FriendAction { Add, Accept, Decline, Remove };

// The site's API about the friends of a linked headset. Throws UserError for every failure, AccountUnlinked
// and GenerationCancelled.
class FriendSite {
public:
    explicit FriendSite(HttpClient& client, std::string address = communityAddress) : client(client), address(std::move(address)) {}

    // Empty if the site does not know friends on headsets.
    std::optional<FriendList> list(const std::string& token, const CancellationToken& cancellation);
    FriendPlays plays(const std::string& token, const std::string& friendId, const CancellationToken& cancellation);
    std::vector<FoundPlayer> find(const std::string& token, const std::string& name, const CancellationToken& cancellation);
    // Answers with how the two stand then.
    Relation act(const std::string& token, const std::string& playerId, FriendAction action, const CancellationToken& cancellation);

private:
    HttpClient& client;
    std::string address;
};

// The friend's plays, those that beat the player first, each difficulty of a level once.
std::vector<FriendPlay> shownPlays(const FriendPlays& plays);
// Such as "Expert: Mia 94%, you 91%", more precise when both would look the same.
std::string friendPlayText(const FriendPlay& play, const std::string& friendName);
// How a friend stands in the list: what they beat you on, else their latest score.
std::string friendText(const Friend& person);
// Empty for players who can be added.
std::string relationText(Relation relation);

}
