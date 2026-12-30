#include "autochart/account_site.hpp"
#include "autochart/errors.hpp"
#include "autochart/friends.hpp"
#include "autochart/player_picture.hpp"
#include "testing.hpp"

#include <algorithm>
#include <map>

using namespace autochart;

namespace {

const std::string site = "https://site.example";
const std::string token = "secret-token";

// Answers with fixed contents by URL, else with the given status.
class FriendServer : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        requests.push_back(request);
        const auto found = contents.find(request.url);
        if (found == contents.end()) {
            return status;
        }
        receive(std::as_bytes(std::span(found->second)), static_cast<std::int64_t>(found->second.size()));
        return 200;
    }

    std::map<std::string, std::string> contents;
    std::vector<HttpRequest> requests;
    int status = 404;
};

std::string levelJson(const std::string& id) {
    return R"({"id": ")" + id + R"(", "version": 1, "title": "Song )" + id + R"(", "songAuthorName": "Someone", "mapper": "Mia",
        "songLicence": "", "durationSeconds": 90, "upvotes": 0, "downvotes": 0, "downloads": 0, "coverUrl": "",
        "difficulties": [{"characteristic": "Standard", "name": "Expert", "notes": 200, "notesPerSecond": 2.2}],
        "archiveUrl": "https://site.example/api/files/)" +
           id + R"(.zip", "archiveSha256": "00"})";
}

std::string playJson(const std::string& id, const std::string& more, const std::string& difficulty = "Expert") {
    return R"({"characteristic": "Standard", "difficulty": ")" + difficulty + R"(", "accuracy": 0.94319, "isBeingChecked": false, )" +
           more + R"(, "level": )" + levelJson(id) + "}";
}

const std::string ahead = R"("beatsYou": true, "ownAccuracy": 0.9102)";
const std::string behind = R"("beatsYou": false)";

FriendPlay playOf(const std::string& id, bool beatsYou) {
    return {.level = {.id = id, .title = "Song " + id}, .accuracy = 0.5, .beatsYou = beatsYou};
}

}

TEST(theFriendsAndTheirRequestsAreRead) {
    FriendServer client;
    client.contents[site + "/api/v1/headset/friends"] =
        R"({"friends": [{"id": "ben1", "name": "Ben", "beatCount": 2, "plays": [)" + playJson("a1", ahead) + "," +
        playJson("a2", behind, "Easy") + R"(], "somethingNew": 1}, {"id": "../x", "name": "Bad", "beatCount": 0, "plays": []}],
        "requests": [{"id": "carl1", "name": "Carl"}]})";
    const std::optional<FriendList> list = FriendSite(client, site).list(token, CancellationToken());
    CHECK(list && list->friends.size() == 1 && list->requests.size() == 1);
    CHECK(client.requests.front().headers.front() == std::pair(std::string("Authorization"), "Bearer " + token));

    const Friend& ben = list->friends.front();
    // The level of the second play has no Easy difficulty.
    CHECK(ben.plays.size() == 1 && ben.beatCount == 2);
    CHECK(ben.plays[0].beatsYou && ben.plays[0].level.title == "Song a1");
    CHECK(friendPlayText(ben.plays[0], "Ben") == "Expert: Ben 94%, you 91%");
    CHECK(friendText(ben) == "Beats you on 2 scores");
}

TEST(aSiteWithoutFriendsGivesNoList) {
    FriendServer client;
    CHECK(!FriendSite(client, site).list(token, CancellationToken()));
    client.status = 401;
    CHECK_THROWS(FriendSite(client, site).list(token, CancellationToken()), AccountUnlinked);
    client.status = 500;
    CHECK_THROWS(FriendSite(client, site).list(token, CancellationToken()), UserError);
    client.contents[site + "/api/v1/headset/friends"] = R"({"friends": [{}], "requests": []})";
    CHECK_THROWS(FriendSite(client, site).list(token, CancellationToken()), UserError);
}

TEST(aFriendsPlaysComeWithTheOnesThatBeatYouFirst) {
    FriendServer client;
    client.contents[site + "/api/v1/headset/friends/ben1"] =
        R"({"plays": [)" + playJson("new", behind) + "," + playJson("old", ahead) + R"(], "beatYou": [)" + playJson("old", ahead) + "]}";
    FriendSite friends(client, site);
    const std::vector<FriendPlay> shown = shownPlays(friends.plays(token, "ben1", CancellationToken()));
    CHECK(shown.size() == 2 && shown[0].level.id == "old" && shown[1].level.id == "new");
    CHECK(friendPlayText(shown[1], "Ben") == "Expert: Ben 94%");
    CHECK_THROWS(friends.plays(token, "gone", CancellationToken()), UserError);
}

TEST(playersAreFoundByName) {
    FriendServer client;
    client.contents[site + "/api/v1/headset/players?name=m%20a"] =
        R"({"players": [{"id": "m1", "name": "M A", "relation": "none"}, {"id": "m2", "name": "Ma", "relation": "sent"}]})";
    const std::vector<FoundPlayer> players = FriendSite(client, site).find(token, "m a", CancellationToken());
    CHECK(players.size() == 2 && players[0].relation == Relation::None && players[1].relation == Relation::Sent);
    CHECK(relationText(players[0].relation).empty() && relationText(players[1].relation) == "Request sent");
}

TEST(friendActionsSayWhatToDo) {
    FriendServer client;
    client.contents[site + "/api/v1/headset/friends/m1"] = R"({"relation": "friends"})";
    FriendSite friends(client, site);
    CHECK(friends.act(token, "m1", FriendAction::Accept, CancellationToken()) == Relation::Friends);
    CHECK(client.requests.back().body == R"({"action":"accept"})");
    CHECK(std::ranges::count(client.requests.back().headers, std::pair<std::string, std::string>("Content-Type", "application/json")) == 1);
    friends.act(token, "m1", FriendAction::Decline, CancellationToken());
    CHECK(client.requests.back().body == R"({"action":"decline"})");
    client.status = 409;
    CHECK_THROWS(friends.act(token, "m2", FriendAction::Add, CancellationToken()), UserError);
}

TEST(aFriendWithoutRivalryShowsTheLatestScore) {
    CHECK(friendText({}) == "No scores yet");
    CHECK(friendText({.plays = {playOf("x", false)}}) == "50.00% on Song x");
    CHECK(friendText({.plays = {playOf("x", true)}, .beatCount = 1}) == "Beats you on 1 score");
}

TEST(closeScoresAreToldApart) {
    FriendPlay play{.difficulty = Difficulty::ExpertPlus, .accuracy = 0.9431, .ownAccuracy = 0.9402};
    CHECK(friendPlayText(play, "Ben") == "Expert+: Ben 94.31%, you 94.02%");
    play.ownAccuracy = 0.8999;
    play.isBeingChecked = true;
    CHECK(friendPlayText(play, "Ben") == "Expert+: Ben 94%, you 89%, being checked");
}

TEST(aPlayersPictureShowsTheirFirstLetter) {
    CHECK(playerPicture("beat Baker", "a").letter == U'B');
    CHECK(playerPicture("\xC3\xB6zil", "a").letter == U'\u00D6');
    CHECK(playerPicture("\xE3\x81\x82", "a").letter == U'\u3042');
    CHECK(playerPicture("", "a").letter == U'?' && playerPicture("\xFF", "a").letter == U'?');
    CHECK(playerPicture("Ben", "a").color == playerPicture("Renamed", "a").color);
    CHECK(playerPicture("Ben", "a").color != playerPicture("Ben", "b").color);
}

TEST(theLeaderboardAmongFriendsIsAskedFor) {
    FriendServer client;
    const std::string url = site + "/api/v1/levels/ab1/leaderboard?characteristic=Standard&difficulty=Hard&scope=friends";
    client.contents[url] = R"({"stars": 2, "places": []})";
    CommunitySite(client, site).board({.id = "ab1"}, Difficulty::Hard, token, CancellationToken(), true);
    CHECK(client.requests.back().url == url);
}
