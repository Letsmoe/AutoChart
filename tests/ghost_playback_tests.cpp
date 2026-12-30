#include "autochart/community_levels.hpp"
#include "autochart/ghost_playback.hpp"
#include "testing.hpp"

#include <zlib.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string_view>

using namespace autochart;

namespace {

PlayPose poseAt(float x, float angle) {
    return {.position = {x, 1.2f, 0.3f}, .rotation = {std::sin(angle / 2), 0, 0, std::cos(angle / 2)}};
}

PlayEvent cutAt(float seconds, int row = 0) {
    return {.row = row,
            .noteSeconds = seconds,
            .seconds = seconds,
            .saberSpeed = 9,
            .cutPoint = {-0.3f, 0.85f + 0.55f * static_cast<float>(row), 1},
            .cutDistance = 0,
            .beforeRating = 1,
            .afterRating = 1};
}

PlayRecording recording() {
    PlayRecording result{.levelHash = std::string(64, 'a'),
                         .characteristic = "Standard",
                         .difficulty = "Expert",
                         .score = 0,
                         .isLeftHanded = true,
                         .modVersion = "1.0.0",
                         .gameVersion = "1.45.3",
                         .frames = {},
                         .events = {}};
    for (int index = 0; index < 600; index++) {
        const float angle = std::sin(static_cast<float>(index) / 5);
        result.frames.push_back(
            {.seconds = 1 + index / 60.0, .head = poseAt(0, 0), .leftSaber = poseAt(-0.3f, angle), .rightSaber = poseAt(0.5f, -angle)});
    }
    for (int index = 0; index < 6; index++) {
        result.events.push_back(cutAt(2.0f + static_cast<float>(index), index % 3));
    }
    // The multiplier is 1 for the first cut, 2 for the next four and 4 for the sixth.
    result.score = 115 * (1 + 4 * 2 + 4);
    return result;
}

std::vector<std::byte> bytesOf(std::string_view text) {
    const auto* start = reinterpret_cast<const std::byte*>(text.data());
    return {start, start + text.size()};
}

std::string fileOf(const PlayRecording& play) {
    return *playFile(waitingPlay(play), "ticket");
}

std::string deflated(const std::string& content) {
    z_stream stream{};
    CHECK(deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
    std::string packed(deflateBound(&stream, static_cast<uLong>(content.size())), '\0');
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(content.data()));
    stream.avail_in = static_cast<uInt>(content.size());
    stream.next_out = reinterpret_cast<Bytef*>(packed.data());
    stream.avail_out = static_cast<uInt>(packed.size());
    CHECK(deflate(&stream, Z_FINISH) == Z_STREAM_END);
    packed.resize(stream.total_out);
    deflateEnd(&stream);
    return packed;
}

std::string inflated(const std::string& packed) {
    z_stream stream{};
    CHECK(inflateInit2(&stream, -MAX_WBITS) == Z_OK);
    std::string content(100'000, '\0');
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(packed.data()));
    stream.avail_in = static_cast<uInt>(packed.size());
    stream.next_out = reinterpret_cast<Bytef*>(content.data());
    stream.avail_out = static_cast<uInt>(content.size());
    CHECK(inflate(&stream, Z_FINISH) == Z_STREAM_END);
    content.resize(stream.total_out);
    inflateEnd(&stream);
    return content;
}

const std::string fileStart("ACRP\x01\x00\x00\x00", 8);

std::string contentOf(const PlayRecording& play) {
    return inflated(fileOf(play).substr(fileStart.size()));
}

bool isRead(const std::string& file) {
    return readPlayFile(bytesOf(file)).has_value();
}

bool isReadContent(const std::string& content) {
    return isRead(fileStart + deflated(content));
}

std::string withHead(const std::string& content, const std::string& head) {
    const auto oldBytes = static_cast<unsigned char>(content[0]) + 256 * static_cast<unsigned char>(content[1]);
    std::string changed{static_cast<char>(head.size() & 0xff), static_cast<char>(head.size() >> 8), 0, 0};
    return changed + head + content.substr(4 + oldBytes);
}

std::string headOf(const std::string& content) {
    const auto headBytes = static_cast<unsigned char>(content[0]) + 256 * static_cast<unsigned char>(content[1]);
    return content.substr(4, headBytes);
}

std::string replaced(std::string text, const std::string& from, const std::string& to) {
    const std::size_t at = text.find(from);
    CHECK(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

bool isNear(float first, float second, float slack = 0.002f) {
    return std::abs(first - second) <= slack;
}

class ReplaySite : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        headers = request.headers;
        const auto found = contents.find(request.url);
        if (found == contents.end()) {
            return 404;
        }
        receive(bytesOf(found->second), static_cast<std::int64_t>(found->second.size()));
        return 200;
    }

    std::map<std::string, std::string> contents;
    std::vector<std::pair<std::string, std::string>> headers;
};

TEST(readsTheFileOfAPlayAsItWasRecorded) {
    const PlayRecording original = recording();
    const std::optional<PlayRecording> read = readPlayFile(bytesOf(fileOf(original)));
    CHECK(read.has_value());
    CHECK(read->levelHash == original.levelHash && read->difficulty == "Expert" && read->isLeftHanded);
    CHECK(read->score == original.score);
    CHECK(read->frames.size() == 600 && read->events.size() == 6);
    CHECK(std::abs(read->frames[599].seconds - original.frames[599].seconds) < 0.001);
    CHECK(isNear(read->frames[30].rightSaber.position[0], 0.5f));
    for (std::size_t part = 0; part < 4; part++) {
        CHECK(isNear(read->frames[30].leftSaber.rotation[part], original.frames[30].leftSaber.rotation[part]));
    }
    CHECK(read->events[2].row == 2 && isNear(read->events[2].cutPoint[1], 1.95f));
}

TEST(refusesFilesThatAreNoRecordings) {
    const std::string file = fileOf(recording());
    CHECK(!isRead(""));
    CHECK(!isRead("ACRP"));
    CHECK(!isRead("not a recording at all"));
    CHECK(!isRead(fileStart + "garbage"));
    CHECK(!isRead(replaced(file, fileStart, std::string("ACRP\x02\x00\x00\x00", 8))));
    CHECK(!isRead(file.substr(0, file.size() / 2)));
    CHECK(!isRead(fileStart + deflated(std::string(13'000'000, '\0'))));
    CHECK(!isRead(fileStart + std::string(maxPlayFileBytes, '\0')));
}

TEST(refusesDamagedContent) {
    const std::string content = contentOf(recording());
    CHECK(isReadContent(content));
    CHECK(!isReadContent(""));
    CHECK(!isReadContent(content.substr(0, content.size() - 1)));
    CHECK(!isReadContent(content + "x"));
    CHECK(!isReadContent(std::string("\xff\xff\xff\xff", 4) + content.substr(4)));
    std::string unknownEvent = content;
    unknownEvent[content.size() - 28] = 9;
    CHECK(!isReadContent(unknownEvent));
    std::string brokenTime = content;
    brokenTime.replace(content.size() - 28 + 4, 4, std::string("\x00\x00\xc0\x7f", 4));
    CHECK(!isReadContent(brokenTime));
}

TEST(refusesBrokenHeads) {
    const std::string content = contentOf(recording());
    const std::string head = headOf(content);
    CHECK(isReadContent(withHead(content, head)));
    CHECK(!isReadContent(withHead(content, "{")));
    CHECK(!isReadContent(withHead(content, "[]")));
    CHECK(!isReadContent(withHead(content, replaced(head, R"("frameCount":600)", R"("frameCount":599)"))));
    CHECK(!isReadContent(withHead(content, replaced(head, R"("frameCount":600)", R"("frameCount":-1)"))));
    CHECK(!isReadContent(withHead(content, replaced(head, R"("frameCount":600)", R"("frameCount":4000000000000)"))));
    CHECK(!isReadContent(withHead(content, replaced(head, R"("eventCount":6)", R"("eventCount":"6")"))));
    CHECK(!isReadContent(withHead(content, replaced(head, R"("score":1495)", R"("score":1e99)"))));
    CHECK(!isReadContent(withHead(content, replaced(head, R"("Expert")", "7"))));
    CHECK(!isReadContent(withHead(content, replaced(head, "Expert", std::string(101, 'E')))));
}

TEST(neverCrashesOnAChangedByte) {
    const std::string content = contentOf(recording());
    for (std::size_t at = 0; at < content.size(); at += 37) {
        std::string changed = content;
        changed[at] = static_cast<char>(~changed[at]);
        const std::optional<PlayRecording> read = readPlayFile(bytesOf(fileStart + deflated(changed)));
        if (read) {
            CHECK(ScoreTimeline(*read, 0).scoreAt(100) >= 0);
        }
    }
}

TEST(movesTheGhostBetweenFrames) {
    std::vector<PlayFrame> frames{{.seconds = 1, .head = {}, .leftSaber = poseAt(0, 0), .rightSaber = poseAt(1, 0)},
                                  {.seconds = 1.2, .head = {}, .leftSaber = poseAt(1, 1), .rightSaber = poseAt(1, 0)},
                                  {.seconds = 3, .head = {}, .leftSaber = poseAt(1, 1), .rightSaber = poseAt(1, 0)}};
    for (float& part : frames[1].rightSaber.rotation) {
        part = -part;
    }
    const std::optional<GhostSabers> sabers = ghostSabersAt(frames, 1.1);
    CHECK(sabers.has_value());
    CHECK(isNear(sabers->left.position[0], 0.5f));
    CHECK(isNear(sabers->left.rotation[0], std::sin(0.25f)));
    // The same rotation with the other sign does not turn the long way.
    CHECK(isNear(sabers->right.rotation[3], 1));
    CHECK(!ghostSabersAt(frames, 0.9));
    CHECK(!ghostSabersAt(frames, 2));
    CHECK(!ghostSabersAt(frames, 3.1));
    CHECK(ghostSabersAt(frames, 3).has_value());
    CHECK(!ghostSabersAt({}, 1));
}

TEST(mirrorsForTheOtherHand) {
    std::vector<PlayFrame> frames{
        {.seconds = 0, .head = {}, .leftSaber = {.position = {-0.3f, 1, 0}, .rotation = {0.5f, 0.5f, 0.5f, 0.5f}}, .rightSaber = {}}};
    mirrorSabers(frames);
    CHECK(isNear(frames[0].rightSaber.position[0], 0.3f));
    CHECK(frames[0].rightSaber.rotation == (std::array<float, 4>{0.5f, -0.5f, -0.5f, 0.5f}));
    CHECK(isNear(frames[0].leftSaber.position[0], 0));
}

TEST(raisesTheGhostToThePlayersNotes) {
    const std::vector<PlayEvent> events = recording().events;
    CHECK(isNear(heightShift(events, {1.05f, 1.6f, 2.15f}), 0.2f));
    CHECK(isNear(heightShift(events, {0.75f, 1.3f, 1.85f}), -0.1f));
    CHECK(isNear(heightShift(events, {5, 5, 5}), 0.6f));
    CHECK(heightShift({events[0]}, {2, 2, 2}) == 0);
}

TEST(countsTheScoreOfARecordingAsTheGameDoes) {
    const PlayRecording play = recording();
    const ScoreTimeline timeline(play, 0);
    CHECK(timeline.scoreAt(0) == 0);
    CHECK(timeline.scoreAt(2.1) == 0);
    CHECK(timeline.scoreAt(2.5) == 115);
    CHECK(timeline.scoreAt(3.5) == 115 * 3);
    CHECK(timeline.scoreAt(100) == play.score);
}

TEST(halvesTheMultiplierAfterAMistake) {
    PlayRecording play = recording();
    play.events[2].kind = PlayEventKind::Miss;
    play.score = 115 + 115 * 2 + 115 + 115 * 2 + 115 * 2;
    CHECK(ScoreTimeline(play, 0).scoreAt(100) == play.score);
}

TEST(countsFromWhereThePracticeStarts) {
    const ScoreTimeline timeline(recording(), 5);
    // Three notes are left, and the multiplier starts again.
    CHECK(timeline.scoreAt(5) == 0);
    CHECK(timeline.scoreAt(100) == 115 * (1 + 2 + 2));
}

TEST(writesTheDifference) {
    std::array<char16_t, 16> text{};
    CHECK(std::u16string_view(text.data(), writeDifference(1234, text)) == u"+1234");
    CHECK(std::u16string_view(text.data(), writeDifference(-5, text)) == u"-5");
    CHECK(std::u16string_view(text.data(), writeDifference(0, text)) == u"0");
    CHECK(writeDifference(-2147483647, std::span(text).first(4)) == 4);
}

const std::string site = "https://site.example";

TEST(asksWhomThePlayerMayRace) {
    ReplaySite client;
    client.contents[site + "/api/v1/levels/ab1/ghosts?characteristic=Standard&difficulty=Expert"] =
        R"({"friends": [{"playId": "p1", "playerName": "Mia", "accuracy": 0.9}],
            "others": [{"playId": "../secret", "playerName": "Eve", "accuracy": 1},
                       {"playId": "p2", "playerName": "Ben", "accuracy": 0.8}],
            "own": {"playId": "p3", "playerName": "Me", "accuracy": 0.7}})";
    CommunitySite community(client, site);
    const RaceChoices choices = community.raceChoices({.id = "ab1"}, Difficulty::Expert, "key", CancellationToken());
    CHECK(choices.friends.size() == 1 && choices.friends[0].playerName == "Mia");
    CHECK(choices.others.size() == 1 && choices.others[0].playId == "p2");
    CHECK(choices.own && choices.own->playId == "p3");
    CHECK(std::ranges::any_of(client.headers, [](const auto& header) { return header.second == "Bearer key"; }));
    CHECK_THROWS(community.raceChoices({.id = "none"}, Difficulty::Expert, "", CancellationToken()), UserError);
}

TEST(downloadsAReplay) {
    ReplaySite client;
    client.contents[site + "/api/v1/plays/p1/replay"] = fileOf(recording());
    client.contents[site + "/api/v1/plays/p2/replay"] = "broken";
    CommunitySite community(client, site);
    CHECK(community.replay("p1", "", CancellationToken()).frames.size() == 600);
    CHECK_THROWS(community.replay("p2", "", CancellationToken()), UserError);
    CHECK_THROWS(community.replay("p3", "", CancellationToken()), ReplayGone);
}

std::string sentAnswer(const std::string& code, const std::string& archiveUrl) {
    return R"({"sent": {"code": ")" + code +
           R"(", "playId": "p1", "playerName": "Mia", "score": 1000, "accuracy": 0.9, "characteristic": "Standard",
        "difficulty": "Expert", "sentAt": "2026-12-29T10:00:00.000Z", "level": {"id": "ab1", "version": 1, "title": "Night",
        "songAuthorName": "A", "mapper": "M", "songLicence": "", "durationSeconds": 60, "upvotes": 0, "downvotes": 0,
        "downloads": 0, "coverUrl": "", "archiveUrl": ")" +
           archiveUrl + R"(", "archiveSha256": "00",
        "difficulties": [{"characteristic": "Standard", "name": "Expert", "notes": 10, "notesPerSecond": 2}]}}})";
}

TEST(readsTheDareThatWasSent) {
    ReplaySite client;
    const std::string address = site + "/api/v1/headset/score-link";
    CommunitySite community(client, site);
    CHECK(!community.sentDare("key", CancellationToken()));

    client.contents[address] = R"({"sent": null})";
    CHECK(!community.sentDare("key", CancellationToken()));

    client.contents[address] = sentAnswer("abc", "https://elsewhere.example/1.zip");
    CHECK(!community.sentDare("key", CancellationToken()));
    client.contents[address] = sentAnswer("../up", site + "/api/files/1.zip");
    CHECK(!community.sentDare("key", CancellationToken()));

    client.contents[address] = sentAnswer("abc", site + "/api/files/1.zip");
    const std::optional<SentDare> dare = community.sentDare("key", CancellationToken());
    CHECK(dare && dare->level.id == "ab1" && dare->difficulty == Difficulty::Expert);
    CHECK(dare && dare->opponent.linkCode == "abc" && dare->opponent.scoreToBeat == 1000);
}

TEST(downloadsTheReplayOfADare) {
    ReplaySite client;
    client.contents[site + "/api/v1/score-links/abc/replay"] = fileOf(recording());
    CommunitySite community(client, site);
    CHECK(community.dareReplay("abc", "key", CancellationToken()).frames.size() == 600);
    CHECK_THROWS(community.dareReplay("gone", "key", CancellationToken()), ReplayGone);
}

TEST(makesTheLinkOfAPlayAndShowsItAsItIsTyped) {
    ReplaySite client;
    const std::string address = site + "/api/v1/headset/score-links";
    client.contents[address] = R"({"code": "abc", "path": "/beat/abc"})";
    CommunitySite community(client, site);
    CHECK(community.makeScoreLink("p1", "key", CancellationToken()) == "site.example/beat/abc");
    client.contents[address] = R"({"path": "https://elsewhere.example"})";
    CHECK_THROWS(community.makeScoreLink("p1", "key", CancellationToken()), UserError);
    client.contents.erase(address);
    CHECK_THROWS(community.makeScoreLink("p1", "key", CancellationToken()), UserError);
}

TEST(saysWhetherADareWasBeaten) {
    CHECK(dareResultText("Mia", 100, 120) == "You beat Mia with 120!");
    CHECK(dareResultText("Mia", 100, 100) == "A tie with Mia. One more?");
    CHECK(dareResultText("Mia", 100, 90) == "Mia is still ahead by 10");
}

TEST(theSiteIsNamedWithoutItsScheme) {
    CHECK(siteName() == "autochart.dev");
    CHECK(std::string(siteFolderPrefix).empty());
}

TEST(onlyAnUnchangedClearedRunAnswersADare) {
    const RaceOpponent dare{.playId = "p1", .playerName = "Mia", .scoreToBeat = 100};
    CHECK(dareVerdict(dare, false, true, 120) == "You beat Mia with 120!");
    CHECK(!dareVerdict(dare, true, true, 120));
    CHECK(!dareVerdict(dare, false, false, 120));
    CHECK(!dareVerdict(std::nullopt, false, true, 120));
    CHECK(!dareVerdict(RaceOpponent{.playId = "p1", .playerName = "Mia"}, false, true, 120));
}

}
