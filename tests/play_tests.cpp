#include "autochart/errors.hpp"
#include "autochart/play_recording.hpp"
#include "autochart/play_sync.hpp"
#include "testing.hpp"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <utility>

using namespace autochart;

namespace {

const std::filesystem::path root = "build/test-work/plays";
const std::string site = "https://site.example";
const std::string token = "secret-token";

PlayPose poseAt(float x, float angle) {
    return {.position = {x, 1.2f, 0.3f}, .rotation = {std::sin(angle / 2), 0, 0, std::cos(angle / 2)}};
}

// Two seconds at the given rate, with one event of each kind.
PlayRecording recordingOf(int score, double framesPerSecond = 60) {
    PlayRecording recording{.levelHash = std::string(64, 'a'),
                            .characteristic = "Standard",
                            .difficulty = "Expert",
                            .score = score,
                            .isLeftHanded = false,
                            .modVersion = "1.0.0",
                            .gameVersion = "1.45.3",
                            .frames = {},
                            .events = {}};
    for (int index = 0; index < 2 * framesPerSecond; index++) {
        const float angle = std::sin(static_cast<float>(index) / 5);
        recording.frames.push_back({.seconds = 1.5 + index / framesPerSecond,
                                    .head = poseAt(0, 0),
                                    .leftSaber = poseAt(-0.3f, angle),
                                    .rightSaber = poseAt(0.3f, -angle)});
    }
    const PlayEvent cut{.noteSeconds = 2,
                        .seconds = 2.01f,
                        .saberSpeed = 9.5f,
                        .cutPoint = {-0.3f, 1.1f, 1},
                        .cutDistance = 0.0423f,
                        .beforeRating = 1,
                        .afterRating = 0.75f};
    recording.events = {cut, cut, cut, cut, cut};
    recording.events[1].kind = PlayEventKind::BadCut;
    recording.events[2].kind = PlayEventKind::Miss;
    recording.events[2].isLink = true;
    recording.events[2].color = 1;
    recording.events[3].kind = PlayEventKind::Bomb;
    recording.events[3].color = -1;
    recording.events[4].kind = PlayEventKind::WallStart;
    return recording;
}

std::string inflated(const std::string& packed) {
    z_stream stream{};
    CHECK(inflateInit2(&stream, -MAX_WBITS) == Z_OK);
    std::string content(1'000'000, '\0');
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(packed.data()));
    stream.avail_in = static_cast<uInt>(packed.size());
    stream.next_out = reinterpret_cast<Bytef*>(content.data());
    stream.avail_out = static_cast<uInt>(content.size());
    CHECK(inflate(&stream, Z_FINISH) == Z_STREAM_END);
    content.resize(stream.total_out);
    inflateEnd(&stream);
    return content;
}

// Takes every play that comes with one of its tickets.
class RankingServer : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        CHECK(std::ranges::find(request.headers, std::pair<std::string, std::string>("Authorization", "Bearer " + token)) !=
              request.headers.end());
        const std::string path = request.url.substr(site.size());
        paths.push_back(path);
        if (path == "/api/v1/headset/ranking") {
            return reply(rankingStatus, ranking, receive);
        }
        if (path == "/api/v1/headset/plays/tickets") {
            CHECK(!request.body.empty());
            return reply(200, ticketList, receive);
        }
        CHECK(path == "/api/v1/headset/plays");
        plays.push_back(inflated(request.body.substr(8)));
        const int status = std::exchange(nextStatus, laterStatus);
        return reply(status, "{}", receive);
    }

    static int reply(int status, const std::string& content, const BodyReceiver& receive) {
        if (status < 300) {
            receive(std::as_bytes(std::span(content)), static_cast<std::int64_t>(content.size()));
        }
        return status;
    }

    std::string ranking = R"({"agreed": true, "excluded": false})";
    int rankingStatus = 200;
    std::string ticketList = R"({"tickets": ["t1", "t2", "t3"]})";
    int nextStatus = 201;
    int laterStatus = 201;
    std::vector<std::string> paths;
    std::vector<std::string> plays;
};

struct Headset {
    explicit Headset(const std::string& name) : plays(root / name) {
        plays.clear();
    }

    PlaySyncResult sync() {
        AccountSite account(server, site);
        return syncPlays(account, token, plays, CancellationToken());
    }

    WaitingPlays plays;
    RankingServer server;
};

bool holds(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

}

TEST(aPlayIsWrittenInTheFormatOfTheSite) {
    const PlayRecording recording = recordingOf(1234);
    const std::string file = playFile(waitingPlay(recording), "ticket-1").value();
    CHECK(file.starts_with(std::string("ACRP\x01\x00\x00\x00", 8)));
    const std::string content = inflated(file.substr(8));
    const std::size_t headBytes = static_cast<unsigned char>(content[0]) + 256 * static_cast<unsigned char>(content[1]);
    const std::string head = content.substr(4, headBytes);
    CHECK(holds(head, R"("ticket":"ticket-1")") && holds(head, R"("score":1234)") && holds(head, R"("frameCount":120)"));
    CHECK(holds(head, R"("startSeconds":1.5)") && holds(head, R"("eventCount":5)"));
    CHECK(content.size() == 4 + headBytes + 120 * 44 + 5 * 28);

    const std::string link = content.substr(content.size() - 3 * 28, 28);
    CHECK(link[0] == 2 && link[1] == 3);
    // The files for the site's own test of the format.
    std::filesystem::create_directories(root);
    std::ofstream(root / "sample.acrp", std::ios::binary) << file;
}

TEST(aDamagedWaitingPlayIsNotSent) {
    const std::string waiting = waitingPlay(recordingOf(1));
    CHECK(!playFile(waiting.substr(0, waiting.size() - 1), "t"));
    CHECK(!playFile("", "t"));
    CHECK(!playFile("no head\nrest", "t"));
}

TEST(atMostSixtyFramesASecondAreKept) {
    for (const double rate : {72.0, 90.0, 120.0}) {
        std::vector<PlayFrame> frames;
        for (int index = 0; index < 10 * rate; index++) {
            const double seconds = index / rate;
            if (isFrameDue(frames, seconds)) {
                frames.push_back({.seconds = seconds});
            }
        }
        CHECK(frames.size() <= 610 && frames.size() >= 350);
    }
}

TEST(waitingPlaysAreSentOnceInTheirOrder) {
    Headset headset("order");
    headset.plays.add(waitingPlay(recordingOf(111)));
    headset.plays.add(waitingPlay(recordingOf(222)));
    const PlaySyncResult result = headset.sync();
    CHECK(result.sent == 2 && result.waiting == 0 && result.refused == 0);
    CHECK(holds(headset.server.plays.at(0), R"("score":111)") && holds(headset.server.plays.at(0), R"("ticket":"t1")"));
    CHECK(holds(headset.server.plays.at(1), R"("score":222)") && holds(headset.server.plays.at(1), R"("ticket":"t2")"));
    CHECK(headset.plays.files().empty());
    CHECK(headset.sync().sent == 0);
}

TEST(withoutConsentNothingIsSentAndWaitingPlaysAreDeleted) {
    for (const std::string ranking : {R"({"agreed": false, "excluded": false})", R"({"agreed": true, "excluded": true})"}) {
        Headset headset("consent");
        headset.server.ranking = ranking;
        headset.plays.add(waitingPlay(recordingOf(1)));
        CHECK(!headset.sync().ranking.takesPart());
        CHECK(headset.server.paths == std::vector<std::string>{"/api/v1/headset/ranking"});
        CHECK(headset.plays.files().empty());
    }
    Headset withOlderSite("older-site");
    withOlderSite.server.rankingStatus = 404;
    CHECK(!withOlderSite.sync().ranking.takesPart());
}

TEST(aPlayThatComesTooEarlyWaits) {
    Headset headset("early");
    headset.plays.add(waitingPlay(recordingOf(1)));
    headset.plays.add(waitingPlay(recordingOf(2)));
    headset.server.nextStatus = 425;
    const PlaySyncResult result = headset.sync();
    CHECK(result.sent == 0 && result.waiting == 2);
    CHECK(headset.server.plays.size() == 1);
    CHECK(headset.sync().sent == 2);
}

TEST(aPlayTriesAnotherTicketAndARefusedOneIsDropped) {
    Headset headset("tickets");
    headset.plays.add(waitingPlay(recordingOf(1)));
    headset.server.nextStatus = 410;
    CHECK(headset.sync().sent == 1);
    CHECK(holds(headset.server.plays.back(), R"("ticket":"t2")"));

    headset.plays.add(waitingPlay(recordingOf(2)));
    headset.server.nextStatus = 422;
    const PlaySyncResult result = headset.sync();
    CHECK(result.refused == 1 && result.waiting == 0);
    CHECK(headset.plays.files().empty());
    CHECK(std::filesystem::exists(root / "tickets" / "refused"));
    CHECK(headset.sync().refused == 0);
}

TEST(aFailureKeepsThePlayForLater) {
    Headset headset("failure");
    headset.plays.add(waitingPlay(recordingOf(1)));
    for (const int status : {429, 500, 503}) {
        headset.server.nextStatus = status;
        CHECK_THROWS(headset.sync(), UserError);
        CHECK(headset.plays.files().size() == 1);
    }
    headset.server.nextStatus = 401;
    CHECK_THROWS(headset.sync(), AccountUnlinked);
}

TEST(theOldestWaitingPlayMakesRoom) {
    Headset headset("many");
    for (int index = 0; index < 60; index++) {
        headset.plays.add("play " + std::to_string(index));
    }
    const std::vector<std::filesystem::path> files = headset.plays.files();
    CHECK(files.size() == 50);
    std::ifstream first(files.front());
    std::string text;
    std::getline(first, text);
    CHECK(text == "play 10");
}
