#include "autochart/account_site.hpp"
#include "autochart/playlists.hpp"
#include "testing.hpp"

#include <map>
#include <set>

using namespace autochart;

namespace {

const std::string site = "https://site.example";

// Answers the playlists' address with the given status and content.
class PlaylistSite : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        asked.push_back(request.url);
        headers = {request.headers.begin(), request.headers.end()};
        if (status == 200) {
            receive(std::as_bytes(std::span(content)), static_cast<std::int64_t>(content.size()));
        }
        return status;
    }

    std::string content;
    int status = 200;
    std::vector<std::string> asked;
    std::map<std::string, std::string> headers;
};

std::string levelJson(const std::string& id, const std::string& archiveAddress = site) {
    return R"({"id": ")" + id + R"(", "version": 2, "title": "Made up )" + id + R"(", "songName": "s", "songAuthorName": "Nobody",
        "songLicence": "", "mapper": "Mia", "durationSeconds": 60,
        "difficulties": [{"characteristic": "Standard", "name": "Hard", "notes": 10, "notesPerSecond": 1}],
        "upvotes": 0, "downvotes": 0, "downloads": 0, "coverUrl": "", "archiveUrl": ")" +
           archiveAddress + R"(/api/files/)" + id + R"(.zip", "archiveBytes": 1, "archiveSha256": "00"})";
}

CommunityLevel level(const std::string& id) {
    return {.id = id, .version = 1};
}

std::string idOf(const std::optional<CommunityLevel>& found) {
    if (!found) {
        return "";
    }
    return found->id;
}

struct Shelf {
    std::set<std::string> installed;
    std::set<std::string> everInstalled;

    LevelPresence presence() const {
        return {
            .isInstalled = [this](const CommunityLevel& asked) { return installed.contains(asked.id); },
            .wasInstalled = [this](const CommunityLevel& asked) { return everInstalled.contains(asked.id); },
        };
    }
};

std::string idsOf(const std::vector<CommunityLevel>& levels) {
    std::string ids;
    for (const CommunityLevel& entry : levels) {
        ids += entry.id;
    }
    return ids;
}

}

TEST(playlistsAreReadFromTheSitesAnswer) {
    PlaylistSite client;
    client.content = R"({"playlists": [{"id": "p1", "title": "Evening", "description": "", "owner": "Jo", "somethingNew": 1,
        "levels": [)" +
                     levelJson("b") + "," + levelJson("x", "https://elsewhere.example") + "," + levelJson("a") + R"(]},
        {"id": "p2", "title": "Empty", "description": "Later", "owner": "Jo", "levels": []}]})";
    const auto playlists = AccountSite(client, site).playlists("secret", CancellationToken());
    CHECK(client.asked == std::vector<std::string>{site + "/api/v1/headset/playlists"});
    CHECK(client.headers.at("Authorization") == "Bearer secret");
    CHECK(playlists && playlists->size() == 2);
    const Playlist& first = playlists->front();
    CHECK(first.id == "p1" && first.title == "Evening" && first.owner == "Jo" && first.description.empty());
    CHECK(idsOf(first.levels) == "ba");
    CHECK(playlists->back().levels.empty() && playlists->back().description == "Later");
}

TEST(aSiteWithoutPlaylistsIsNoFailure) {
    PlaylistSite client;
    client.status = 404;
    CHECK(!AccountSite(client, site).playlists("secret", CancellationToken()));
}

TEST(refusedAndUnreadablePlaylistsAreErrors) {
    PlaylistSite client;
    AccountSite account(client, site);
    client.status = 401;
    CHECK_THROWS(account.playlists("secret", CancellationToken()), AccountUnlinked);
    client.status = 403;
    CHECK_THROWS(account.playlists("secret", CancellationToken()), UserError);
    client.status = 200;
    for (const char* answer : {"", "<html>", "[]", "{}", R"({"playlists": [{}]})"}) {
        client.content = answer;
        CHECK_THROWS(account.playlists("secret", CancellationToken()), UserError);
    }
}

TEST(missingLevelsKeepTheOrderOfThePlaylist) {
    const Playlist playlist{.levels = {level("c"), level("a"), level("b")}};
    const Shelf shelf{.installed = {"a"}, .everInstalled = {}};
    CHECK(idsOf(missingLevels(playlist, shelf.presence().isInstalled)) == "cb");
}

TEST(missingLevelsComeByThemselvesOnceAndInOrder) {
    const std::vector<Playlist> playlists{{.levels = {level("c"), level("a"), level("d")}}, {.levels = {level("c"), level("b")}}};
    Shelf shelf{.installed = {"a"}, .everInstalled = {"a", "d"}};
    PlaylistQueue queue;
    CHECK(!queue.next(playlists, false, shelf.presence()));
    CHECK(idOf(queue.next(playlists, true, shelf.presence())) == "c");
    CHECK(idOf(queue.next(playlists, true, shelf.presence())) == "b");
    CHECK(!queue.next(playlists, true, shelf.presence()));
}

TEST(requestedLevelsComeAgainAndStoppedOnesDoNot) {
    const std::vector<Playlist> playlists{{.levels = {level("a"), level("b")}}};
    Shelf shelf{.installed = {}, .everInstalled = {"a", "b"}};
    PlaylistQueue queue;
    queue.request(playlists.front().levels);
    CHECK(queue.isWaiting(level("a"), false, shelf.presence()));
    CHECK(idOf(queue.next(playlists, false, shelf.presence())) == "a");
    CHECK(!queue.isWaiting(level("a"), false, shelf.presence()));
    queue.stop(playlists.front().levels);
    CHECK(!queue.next(playlists, true, shelf.presence()));
    queue.request({level("b")});
    CHECK(idOf(queue.next(playlists, false, shelf.presence())) == "b");
}

TEST(playlistCountsAreInPlainWords) {
    CHECK(levelCountText(0) == "No levels" && levelCountText(1) == "1 level" && levelCountText(12) == "12 levels");
    CHECK(downloadedText(0, 0) == "No levels");
    CHECK(downloadedText(3, 12) == "3 of 12 downloaded");
    CHECK(downloadedText(12, 12) == "All downloaded");
}
