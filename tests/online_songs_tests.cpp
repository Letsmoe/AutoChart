#include "autochart/download_queue.hpp"
#include "autochart/errors.hpp"
#include "autochart/online_songs.hpp"
#include "testing.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <deque>
#include <fstream>
#include <iterator>
#include <map>
#include <thread>

using namespace autochart;
using Json = nlohmann::json;

namespace {

const std::filesystem::path root = "build/test-work/online";
const std::filesystem::path earlierDownload = root / "earlier.m4a";
const std::string audioAddress = "https://audio.example/best";

struct Answer {
    int status = 200;
    std::string body;
    // 0 stands for the body's own size.
    std::int64_t announcedBytes = 0;
};

// Answers by the first address part that fits; the last answer of each part repeats.
class ScriptedClient : public HttpClient {
public:
    std::map<std::string, std::deque<Answer>> answers;
    std::vector<HttpRequest> requests;

    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken& cancellation) override {
        cancellation.throwIfCancelled();
        requests.push_back(request);
        const Answer answer = nextAnswer(request.url);
        if (answer.status < 300) {
            const std::int64_t totalBytes = std::max<std::int64_t>(answer.announcedBytes, answer.body.size());
            receive(std::as_bytes(std::span(answer.body)), totalBytes);
        }
        return answer.status;
    }

    int requestCount(const std::string& addressPart) const {
        return static_cast<int>(std::ranges::count_if(
            requests, [&](const HttpRequest& request) { return request.url.find(addressPart) != std::string::npos; }));
    }

private:
    Answer nextAnswer(const std::string& url) {
        const auto scripted = std::ranges::find_if(answers, [&](const auto& entry) { return url.find(entry.first) != std::string::npos; });
        if (scripted == answers.end()) {
            return {.status = 404};
        }
        std::deque<Answer>& remaining = scripted->second;
        const Answer answer = remaining.front();
        if (remaining.size() > 1) {
            remaining.pop_front();
        }
        return answer;
    }
};

Json runs(const std::vector<std::string>& texts) {
    Json list = Json::array();
    for (const std::string& text : texts) {
        list.push_back({{"text", text}});
    }
    return list;
}

Json column(const std::vector<std::string>& texts) {
    return {{"musicResponsiveListItemFlexColumnRenderer", {{"text", {{"runs", runs(texts)}}}}}};
}

Json row(const std::string& videoId, const std::string& title, const std::vector<std::string>& details) {
    const Json covers =
        Json::array({{{"url", "https://covers.example/a=w60-h60-l90-rj"}}, {{"url", "https://covers.example/a=w120-h120-l90-rj"}}});
    return {{"musicResponsiveListItemRenderer",
             {{"playlistItemData", {{"videoId", videoId}}},
              {"thumbnail", {{"musicThumbnailRenderer", {{"thumbnail", {{"thumbnails", covers}}}}}}},
              {"flexColumns", Json::array({column({title}), column(details)})}}}};
}

std::string searchAnswer(const Json& rows) {
    const Json sections = Json::array({{{"itemSectionRenderer", Json::object()}}, {{"musicShelfRenderer", {{"contents", rows}}}}});
    const Json content{{"sectionListRenderer", {{"contents", sections}}}};
    const Json tabs = Json::array({{{"tabRenderer", {{"content", content}}}}});
    return Json{{"contents", {{"tabbedSearchResultsRenderer", {{"tabs", tabs}}}}}}.dump();
}

std::string visitorAnswer(const std::string& visitorId) {
    return Json{{"responseContext", {{"visitorData", visitorId}}}}.dump();
}

std::string playerAnswer(const std::string& status, const std::string& reason = "Not available") {
    return Json{{"playabilityStatus", {{"status", status}, {"reason", reason}}},
                {"streamingData",
                 {{"adaptiveFormats",
                   Json::array({{{"mimeType", "video/mp4; codecs=\"avc1\""}, {"bitrate", 900000}, {"url", "https://audio.example/video"}},
                                {{"mimeType", "audio/webm; codecs=\"opus\""}, {"bitrate", 160000}, {"url", "https://audio.example/webm"}},
                                {{"mimeType", "audio/mp4; codecs=\"mp4a.40.5\""}, {"bitrate", 50000}, {"url", "https://audio.example/low"}},
                                {{"mimeType", "audio/mp4; codecs=\"mp4a.40.2\""}, {"bitrate", 130000}, {"url", audioAddress}},
                                {{"mimeType", "audio/mp4; codecs=\"mp4a.40.2\""}, {"bitrate", 256000}}})}}}}
        .dump();
}

ScriptedClient answeringClient() {
    ScriptedClient client;
    client.answers["visitor_id"] = {{.body = visitorAnswer("first")}, {.body = visitorAnswer("second")}};
    client.answers["/player"] = {{.body = playerAnswer("OK")}};
    client.answers["audio.example"] = {{.body = "sound"}};
    client.answers["covers.example"] = {{.body = "picture"}};
    return client;
}

YouTubeMusic impatient(HttpClient& client) {
    return YouTubeMusic(client, std::chrono::milliseconds(0));
}

std::string content(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

std::filesystem::path emptyFolder() {
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    return root;
}

const OnlineSong exampleSong{
    .videoId = "abc", .title = "Title", .artist = "Artist", .durationSeconds = 60, .coverUrl = "https://covers.example/a=w120-h120-l90-rj"};

}

TEST(onlineSearchReadsSongs) {
    ScriptedClient client = answeringClient();
    const Json rows = Json::array({
        row("one", "First", {"Anna", " & ", "Ben", " \u2022 ", "Album", " \u2022 ", "3:20"}),
        row("two", "Long mix", {"Cem", " \u2022 ", "Album", " \u2022 ", "1:03:20"}),
        row("", "Not playable", {"Dana", " \u2022 ", "Album", " \u2022 ", "2:00"}),
    });
    client.answers["/search"] = {{.body = searchAnswer(rows)}, {.body = "{}"}};
    const std::vector<OnlineSong> songs = impatient(client).search("some \"words\"", CancellationToken());
    CHECK(songs.size() == 1);
    CHECK(songs[0].videoId == "one" && songs[0].title == "First" && songs[0].artist == "Anna, Ben");
    CHECK(songs[0].durationSeconds == 200);
    CHECK(songs[0].coverUrl == "https://covers.example/a=w120-h120-l90-rj");

    const Json body = Json::parse(client.requests.back().body);
    CHECK(body.at("query") == "some \"words\"");
    CHECK(body.at("context").at("client").at("visitorData") == "first");
}

TEST(videosFillInForSongsThatWereNeverReleased) {
    ScriptedClient client = answeringClient();
    const Json songs = Json::array({
        row("unrelated", "Equinox", {"Skrillex", " \u2022 ", "Album", " \u2022 ", "4:22"}),
        row("cover", "Promises of Tears", {"Avicii Fan", " \u2022 ", "Album", " \u2022 ", "4:15"}),
    });
    const Json videos = Json::array({
        row("upload", "AVICII - Promises Of Tears", {"Uploader", " \u2022 ", "2.4K views", " \u2022 ", "4:15"}),
        row("untitled", "Promises", {"Someone", " \u2022 ", "15 views", " \u2022 ", "3:00"}),
        row("live", "Avicii - Promises of Tears", {"Someone", " \u2022 ", "15 watching"}),
    });
    client.answers["/search"] = {{.body = searchAnswer(songs)}, {.body = searchAnswer(videos)}};
    const std::vector<OnlineSong> found = impatient(client).search("avicii promises of tears", CancellationToken());
    CHECK(found.size() == 4);
    CHECK(found[0].videoId == "cover" && found[0].uploader.empty());
    CHECK(found[1].videoId == "upload" && found[1].artist == "AVICII" && found[1].title == "Promises Of Tears");
    CHECK(found[1].uploader == "Uploader");
    CHECK(found[2].videoId == "untitled" && found[2].artist == "Someone");
    CHECK(found[3].videoId == "unrelated");

    CHECK(onlineSongPath("x", found[1]) == "x/AVICII - Promises Of Tears (Uploader).m4a");
    CHECK(onlineSongPath("x", found[2]) == "x/Someone - Promises.m4a");
}

TEST(onlineSearchWithoutResultsIsEmpty) {
    ScriptedClient client = answeringClient();
    client.answers["/search"] = {{.body = "{}"}};
    CHECK(impatient(client).search("nothing", CancellationToken()).empty());
}

TEST(unreadableAnswersAreReported) {
    ScriptedClient client = answeringClient();
    client.answers["/search"] = {{.body = "<html>"}};
    CHECK_THROWS(impatient(client).search("words", CancellationToken()), UserError);
}

TEST(theVisitorIsKeptBetweenRequests) {
    ScriptedClient client = answeringClient();
    client.answers["/search"] = {{.body = "{}"}};
    YouTubeMusic youTube = impatient(client);
    youTube.search("one", CancellationToken());
    youTube.search("two", CancellationToken());
    CHECK(client.requestCount("visitor_id") == 1);
}

TEST(theBestReadableAudioIsChosen) {
    ScriptedClient client = answeringClient();
    CHECK(impatient(client).audioUrl("abc", CancellationToken()) == audioAddress);
}

TEST(refusedSongsAreAskedForUntilAVisitorGetsThem) {
    ScriptedClient client = answeringClient();
    const Answer refusal{.body = playerAnswer("LOGIN_REQUIRED", "Sign in to confirm you're not a bot")};
    std::deque<Answer> answers(50, refusal);
    answers.push_back({.status = 429});
    answers.push_back({.body = playerAnswer("OK")});
    client.answers["/player"] = answers;
    YouTubeMusic youTube = impatient(client);
    const std::filesystem::path destination = emptyFolder() / "song.m4a";
    downloadAudio(client, youTube, "abc", destination, CancellationToken(), [](double) {});
    CHECK(content(destination) == "sound");
    CHECK(client.requestCount("visitor_id") == 51);
}

TEST(songsForAdultsAreNotAskedForAgain) {
    ScriptedClient client = answeringClient();
    client.answers["/player"] = {{.body = playerAnswer("LOGIN_REQUIRED", "Sign in to confirm your age")}};
    YouTubeMusic youTube = impatient(client);
    const auto download = [&] {
        downloadAudio(client, youTube, "abc", emptyFolder() / "song.m4a", CancellationToken(), [](double) {});
        return true;
    };
    CHECK_THROWS(download(), UserError);
    CHECK(client.requestCount("/player") == 1);
}

TEST(askingAgainEndsWhenCancelled) {
    ScriptedClient client = answeringClient();
    client.answers["/player"] = {{.body = playerAnswer("LOGIN_REQUIRED")}};
    YouTubeMusic youTube(client, std::chrono::seconds(100));
    CancellationToken cancellation;
    std::jthread canceller([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
        cancellation.cancel();
    });
    const auto download = [&] {
        downloadAudio(client, youTube, "abc", emptyFolder() / "song.m4a", cancellation, [](double) {});
        return true;
    };
    CHECK_THROWS(download(), GenerationCancelled);
    CHECK(client.requestCount("/player") == 11);
}

TEST(unplayableSongsAreNotRetried) {
    ScriptedClient client = answeringClient();
    client.answers["/player"] = {{.body = playerAnswer("UNPLAYABLE")}};
    CHECK_THROWS(impatient(client).audioUrl("abc", CancellationToken()), UserError);
    CHECK(client.requestCount("/player") == 1);
}

TEST(refusedRequestsAreRetriedAFewTimes) {
    ScriptedClient client = answeringClient();
    client.answers["/search"] = {{.status = 503}, {.status = 403}, {.body = "{}"}};
    CHECK(impatient(client).search("words", CancellationToken()).empty());
    // The fourth asks for videos.
    CHECK(client.requestCount("/search") == 4);

    client.requests.clear();
    client.answers["/search"] = {{.status = 429}};
    CHECK_THROWS(impatient(client).search("words", CancellationToken()), UserError);
    CHECK(client.requestCount("/search") == 3);

    client.requests.clear();
    client.answers["/search"] = {{.status = 400}};
    CHECK_THROWS(impatient(client).search("words", CancellationToken()), UserError);
    CHECK(client.requestCount("/search") == 1);
}

TEST(onlineSongsGetFileNamesTheLibraryReads) {
    CHECK(onlineSongPath("x", exampleSong) == "x/Artist - Title.m4a");
    CHECK(onlineSongPath("x", {.title = "AC/DC?"}) == "x/ACDC.m4a");
    CHECK(onlineSongPath("x", {.title = "...Ready"}) == "x/Ready.m4a");
    CHECK(onlineSongPath("x", {.title = std::string(300, 'a')}).filename().string().size() == 164);
}

TEST(downloadsStoreTheSongAndItsCover) {
    ScriptedClient client = answeringClient();
    YouTubeMusic youTube = impatient(client);
    const std::filesystem::path destination = onlineSongPath(emptyFolder(), exampleSong);
    double lastFraction = 0;
    downloadSong(client, youTube, exampleSong, earlierDownload, destination, CancellationToken(),
                 [&](double fraction) { lastFraction = fraction; });
    CHECK(content(destination) == "sound");
    CHECK(content(root / "Artist - Title.jpg") == "picture");
    CHECK(client.requestCount("a=w544-h544-l90-rj") == 1);
    CHECK(lastFraction == 1);
}

TEST(refusedDownloadsAreRetriedAsAnotherVisitor) {
    ScriptedClient client = answeringClient();
    client.answers["audio.example"] = {{.status = 403}, {.body = "sound"}};
    YouTubeMusic youTube = impatient(client);
    const std::filesystem::path destination = onlineSongPath(emptyFolder(), exampleSong);
    downloadSong(client, youTube, exampleSong, earlierDownload, destination, CancellationToken(), [](double) {});
    CHECK(content(destination) == "sound");
    CHECK(client.requestCount("visitor_id") == 2 && client.requestCount("/player") == 2);

    client.answers["audio.example"] = {{.status = 404}};
    const auto download = [&] {
        downloadSong(client, youTube, exampleSong, earlierDownload, destination, CancellationToken(), [](double) {});
        return true;
    };
    client.requests.clear();
    CHECK_THROWS(download(), UserError);
    CHECK(client.requestCount("audio.example") == 1);
}

TEST(songsThatWereListenedToAreNotDownloadedAgain) {
    ScriptedClient client = answeringClient();
    YouTubeMusic youTube = impatient(client);
    const std::filesystem::path destination = onlineSongPath(emptyFolder(), exampleSong);
    std::ofstream(earlierDownload) << "heard";
    downloadSong(client, youTube, exampleSong, earlierDownload, destination, CancellationToken(), [](double) {});
    CHECK(content(destination) == "heard");
    CHECK(content(root / "Artist - Title.jpg") == "picture");
    CHECK(!std::filesystem::exists(earlierDownload));
    CHECK(client.requestCount("audio.example") == 0);
}

TEST(songsWithoutACoverAreStillDownloaded) {
    ScriptedClient client = answeringClient();
    client.answers["covers.example"] = {{.status = 404}};
    YouTubeMusic youTube = impatient(client);
    const std::filesystem::path destination = onlineSongPath(emptyFolder(), exampleSong);
    downloadSong(client, youTube, exampleSong, earlierDownload, destination, CancellationToken(), [](double) {});
    CHECK(content(destination) == "sound");
    CHECK(!std::filesystem::exists(root / "Artist - Title.jpg"));
}

TEST(incompleteDownloadsLeaveNoFile) {
    ScriptedClient client = answeringClient();
    const std::filesystem::path destination = emptyFolder() / "song.m4a";
    const auto download = [&] {
        downloadFile(client, audioAddress, destination, CancellationToken(), [](double) {});
        return true;
    };
    client.answers["audio.example"] = {{.body = "sou", .announcedBytes = 5}};
    CHECK_THROWS(download(), UserError);
    client.answers["audio.example"] = {{.status = 403}};
    CHECK_THROWS(download(), UserError);
    CHECK(std::filesystem::is_empty(root));
}

TEST(downloadsRunInTheOrderTheyWereAskedFor) {
    DownloadQueue queue;
    CHECK(!queue.next() && !queue.find("one"));
    queue.request({.videoId = "one"});
    queue.request({.videoId = "two"});
    queue.request({.videoId = "one"});
    CHECK(queue.next()->videoId == "one");

    queue.started("one");
    CHECK(queue.next()->videoId == "two");
    queue.interrupted("one");
    CHECK(queue.next()->videoId == "one");
    queue.remove("one");
    CHECK(queue.next()->videoId == "two");
    queue.interrupted("one");
    CHECK(!queue.find("one"));
}

TEST(failedDownloadsWaitUntilAskedForAgain) {
    DownloadQueue queue;
    queue.request({.videoId = "one"});
    queue.failed("one", "refused");
    CHECK(!queue.next());
    CHECK(queue.find("one")->failure == "refused");
    queue.request({.videoId = "one"});
    CHECK(queue.next()->videoId == "one" && queue.find("one")->failure.empty());
}

TEST(cancelledSearchesStop) {
    ScriptedClient client = answeringClient();
    CancellationToken cancellation;
    cancellation.cancel();
    CHECK_THROWS(impatient(client).search("words", cancellation), GenerationCancelled);
}
