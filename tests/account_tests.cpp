#include "autochart/account_site.hpp"
#include "autochart/errors.hpp"
#include "autochart/sha256.hpp"
#include "autochart/song_sync.hpp"
#include "testing.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

using namespace autochart;

namespace {

const std::filesystem::path root = "build/test-work/account";
const std::string site = "https://site.example";
const std::string token = "secret-token";

std::span<const std::byte> bytesOf(const std::string& text) {
    return std::as_bytes(std::span(text));
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void writeFile(const std::filesystem::path& path, const std::string& content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
}

// An account with songs, by name.
class AccountServer : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        requests.push_back(request);
        const auto fixed = answers.find(request.url);
        if (fixed != answers.end()) {
            return reply(fixed->second.first, fixed->second.second, receive);
        }
        if (!hasHeader(request, "Authorization", "Bearer " + token)) {
            return 401;
        }
        if (request.url == site + "/api/v1/headset") {
            return reply(200, listing(), receive);
        }
        if (request.url.starts_with(site + "/api/v1/headset/songs?name=")) {
            return take(request);
        }
        return sendSong(request.url.substr((site + "/api/v1/headset/songs/").size()), receive);
    }

    static bool hasHeader(const HttpRequest& request, const std::string& name, const std::string& value) {
        return std::ranges::find(request.headers, std::pair(name, value)) != request.headers.end();
    }

    std::map<std::string, std::string> songs;
    std::map<std::string, std::pair<int, std::string>> answers;
    std::vector<HttpRequest> requests;
    std::vector<std::string> taken;
    int uploadStatus = 201;
    int downloadStatus = 200;

private:
    static int reply(int status, const std::string& content, const BodyReceiver& receive) {
        if (status < 300) {
            receive(bytesOf(content), static_cast<std::int64_t>(content.size()));
        }
        return status;
    }

    std::string listing() const {
        std::string entries;
        for (const auto& [name, content] : songs) {
            entries += entries.empty() ? "" : ",";
            entries += R"({"id": ")" + name + R"(", "name": ")" + name + R"(", "extension": ".mp3", "bytes": )" +
                       std::to_string(content.size()) + R"(, "sha256": ")" + sha256(bytesOf(content)) + R"("})";
        }
        return R"({"accountName": "Mia", "songs": [)" + entries + "]}";
    }

    int take(const HttpRequest& request) {
        if (uploadStatus == 201) {
            taken.push_back(request.body);
        }
        return uploadStatus;
    }

    int sendSong(const std::string& id, const BodyReceiver& receive) const {
        return reply(downloadStatus, songs.at(id), receive);
    }
};

struct Headset {
    explicit Headset(const std::string& name) : folder(root / name) {
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
    }

    SyncResult sync(const SyncSettings& settings = {}) {
        AccountSite account(server, site);
        SongSync songSync(account,
                          {.downloads = folder / "Songs", .songs = {folder / "Songs", folder / "Music"}, .journal = folder / "sync.txt"});
        SyncResult result;
        songSync.run(token, settings, result, CancellationToken(), [](const std::string&) {});
        return result;
    }

    std::filesystem::path folder;
    AccountServer server;
};

constexpr SyncSettings both{.isDownloading = true, .isUploading = true};

}

TEST(aHeadsetIsLinkedWithACode) {
    AccountServer server;
    AccountSite account(server, site);
    server.answers[site + "/api/v1/headset-links"] = {
        201, R"({"code": "ABCD2345", "secret": "s1", "page": "https://site.example/headset", "expiresInSeconds": 600, "pollSeconds": 4})"};
    const HeadsetLink link = account.startLink(CancellationToken());
    CHECK(link.code == "ABCD2345" && link.secondsToEnter == 600 && link.secondsBetweenQuestions == 4);
    // An empty body would make it a request of another kind.
    CHECK(!server.requests.back().body.empty());
    CHECK(AccountServer::hasHeader(server.requests.back(), "Content-Type", "application/json"));

    const std::string claim = site + "/api/v1/headset-links/claim";
    server.answers[claim] = {202, "{}"};
    CHECK(!account.claimLink(link, CancellationToken()));
    server.answers[claim] = {200, R"({"token": "t1", "accountName": "Mia"})"};
    const std::optional<LinkedAccount> linked = account.claimLink(link, CancellationToken());
    CHECK(linked && linked->token == "t1" && linked->name == "Mia");
    server.answers[claim] = {410, ""};
    CHECK_THROWS(account.claimLink(link, CancellationToken()), UserError);
}

TEST(songsOfTheAccountComeToTheHeadsetOnce) {
    Headset headset("download");
    headset.server.songs = {{"one", "first song"}, {"two", "second song"}};
    CHECK(headset.sync().downloaded == 2);
    CHECK(readFile(headset.folder / "Songs" / "one.mp3") == "first song");
    CHECK(!std::filesystem::exists(headset.folder / "Songs" / ".download"));

    std::filesystem::remove(headset.folder / "Songs" / "one.mp3");
    CHECK(headset.sync().downloaded == 0);
    CHECK(headset.server.taken.empty());
}

TEST(aSongThatIsOnTheHeadsetAlreadyIsNotFetched) {
    Headset headset("present");
    writeFile(headset.folder / "Music" / "Another name.mp3", "first song");
    writeFile(headset.folder / "Songs" / "two.mp3", "something else");
    headset.server.songs = {{"one", "first song"}, {"two", "second song"}};
    CHECK(headset.sync().downloaded == 1);
    CHECK(readFile(headset.folder / "Songs" / "two.mp3") == "something else");
    CHECK(readFile(headset.folder / "Songs" / "two (2).mp3") == "second song");
}

TEST(songsAreOnlySavedToTheAccountWhenThePlayerWantsIt) {
    Headset headset("upload");
    writeFile(headset.folder / "Music" / "Mia & Co - Song.mp3", "my song");
    writeFile(headset.folder / "Music" / "Copy.mp3", "my song");
    headset.server.songs = {{"one", "first song"}};
    CHECK(headset.sync().uploaded == 0);

    const SyncResult result = headset.sync(both);
    CHECK(result.uploaded == 1 && result.downloaded == 0);
    CHECK(headset.server.taken == std::vector<std::string>{"my song"});
    CHECK(headset.sync(both).uploaded == 0);
}

TEST(whatTheSiteRefusesIsNotSentAgain) {
    Headset headset("refused");
    writeFile(headset.folder / "Music" / "Odd.opus", "odd song");
    headset.server.uploadStatus = 422;
    CHECK(headset.sync(both).uploaded == 0);
    headset.server.uploadStatus = 201;
    CHECK(headset.sync(both).uploaded == 0);

    writeFile(headset.folder / "Music" / "New.mp3", "new song");
    headset.server.uploadStatus = 507;
    CHECK(headset.sync(both).isAccountFull);
    headset.server.uploadStatus = 201;
    CHECK(headset.sync(both).uploaded == 1);
}

TEST(blockedAndDamagedSongsAreNotSaved) {
    Headset headset("blocked");
    headset.server.songs = {{"one", "first song"}};
    headset.server.downloadStatus = 451;
    CHECK(headset.sync().downloaded == 0);
    headset.server.downloadStatus = 200;
    headset.server.answers[site + "/api/v1/headset/songs/one"] = {200, "other bytes"};
    CHECK_THROWS(headset.sync(), UserError);
    CHECK(!std::filesystem::exists(headset.folder / "Songs"));
    headset.server.answers.clear();
    CHECK(headset.sync().downloaded == 1);
}

TEST(foreignNamesAndEndingsStayOutOfTheFolder) {
    Headset headset("names");
    const std::string hash = sha256(bytesOf("x"));
    const auto entry = [&](const std::string& id, const std::string& name, const std::string& extension) {
        return R"({"id": ")" + id + R"(", "name": ")" + name + R"(", "extension": ")" + extension + R"(", "bytes": 1, "sha256": ")" + hash +
               R"("})";
    };
    headset.server.answers[site + "/api/v1/headset"] = {200, R"({"songs": [)" + entry("a", "../../up", ".mp3") + "," +
                                                                 entry("b", "library", ".so") + "," + entry("../c", "c", ".mp3") + "]}"};
    headset.server.songs = {{"a", "x"}};
    CHECK(headset.sync().downloaded == 1);
    CHECK(!std::filesystem::exists(root / "up.mp3") && !std::filesystem::exists(headset.folder / "up.mp3"));
    const std::filesystem::directory_iterator files(headset.folder / "Songs");
    CHECK(std::distance(begin(files), end(files)) == 1);
}

TEST(anUnlinkedHeadsetIsTold) {
    AccountServer server;
    AccountSite account(server, site);
    CHECK_THROWS(account.songs("old-token", CancellationToken()), AccountUnlinked);
}
