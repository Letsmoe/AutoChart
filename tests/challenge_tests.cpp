#include "autochart/challenge.hpp"
#include "autochart/errors.hpp"
#include "testing.hpp"

#include <algorithm>
#include <map>

using namespace autochart;
using namespace std::chrono_literals;

namespace {

const std::string site = "https://site.example";
const std::string challengeUrl = site + "/api/v1/challenge";
const std::string ballotUrl = site + "/api/v1/headset/challenge";
const std::string voteUrl = site + "/api/v1/headset/challenge/vote";

// Answers with a fixed status and content by URL, else with 404.
class ChallengeServer : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        requests.push_back(request);
        const auto found = answers.find(request.url);
        if (found == answers.end()) {
            return 404;
        }
        const auto& [status, content] = found->second;
        if (status < 300 || request.keepsRefusalBody) {
            receive(std::as_bytes(std::span(content)), static_cast<std::int64_t>(content.size()));
        }
        return status;
    }

    std::map<std::string, std::pair<int, std::string>> answers;
    std::vector<HttpRequest> requests;
};

std::string entryJson(const std::string& id, const std::string& winner, const std::string& votes,
                      const std::string& characteristic = "Standard") {
    return R"({"id": ")" + id + R"(", "version": 1, "title": "Entry", "songAuthorName": "Someone", "songLicence": "CC BY 4.0",
        "mapper": "Mia", "durationSeconds": 90, "upvotes": 0, "downvotes": 0, "downloads": 0, "coverUrl": "",
        "difficulties": [{"characteristic": ")" +
           characteristic + R"(", "name": "Hard", "notes": 10, "notesPerSecond": 1}],
        "archiveUrl": ")" +
           site + R"(/api/files/1.zip", "archiveSha256": "00", "winner": )" + winner + R"(, "votes": )" + votes + "}";
}

std::string challengeJson(const std::string& phase, const std::string& entries, const std::string& mappingEndsAt) {
    return R"({"challenge": {"id": "c1", "title": "Week 1", "phase": ")" + phase + R"(", "songName": "Test Song",
        "songAuthorName": "Test Artist", "songLicence": "CC BY 4.0", "songLicenceUrl": "", "songSourceUrl": "",
        "mappingStartsAt": "2027-01-01T00:00:00.000Z", "mappingEndsAt": ")" +
           mappingEndsAt + R"(", "votingEndsAt": "2027-01-10T00:00:00Z", "pageUrl": "https://site.example/challenges/c1",
        "somethingNew": 1, "entries": [)" +
           entries + "]}}";
}

std::optional<Challenge> currentFrom(int status, const std::string& content) {
    ChallengeServer server;
    server.answers[challengeUrl] = {status, content};
    return ChallengeSite(server, site).current(CancellationToken());
}

std::string refusalOfVote(int status, const std::string& content) {
    ChallengeServer server;
    server.answers[voteUrl] = {status, content};
    try {
        ChallengeSite(server, site).vote("token", "ab1", CancellationToken());
    } catch (const UserError& failure) {
        return failure.what();
    }
    return "";
}

std::chrono::sys_seconds timeOf(const std::string& text) {
    return parseSiteTime(text).value();
}

}

TEST(theWeeklyChallengeIsRead) {
    const std::string entries = entryJson("ab1", "true", "12") + "," + entryJson("ab2", "false", "null") + "," +
                                entryJson("ab3", "false", "1", "OneSaber") + "," + entryJson("../up", "false", "1");
    const std::optional<Challenge> challenge = currentFrom(200, challengeJson("results", entries, "2027-01-08T00:00:00.000Z"));
    CHECK(challenge && challenge->title == "Week 1" && challenge->phase == ChallengePhase::Results);
    CHECK(challenge->entries.size() == 2 && challenge->entries[0].level.id == "ab1");
    CHECK(challenge->entries[0].isWinner && challenge->entries[0].votes == 12 && !challenge->entries[1].votes);
    CHECK(songText(*challenge) == "Test Song by Test Artist");
    CHECK(licenceText({.songLicence = challenge->songLicence}) == "Song licence: CC BY 4.0");
    CHECK(entriesText(*challenge) == "Winner: Mia" && phaseText(*challenge, timeOf("2027-01-20T00:00:00Z")) == "Results");
    CHECK(entryText(challenge->entries[0]) == "Winner, 12 votes" && entryText(challenge->entries[1]).empty());
    CHECK(entryText({.votes = 1}) == "1 vote" && entryText({.isWinner = true}) == "Winner");
}

TEST(entriesAreCountedAndWinnersNamed) {
    Challenge challenge{.phase = ChallengePhase::Voting};
    CHECK(entriesText(challenge) == "No entries yet");
    challenge.entries.push_back({.level = {.mapper = "Mia"}});
    CHECK(entriesText(challenge) == "1 entry");
    challenge.entries.push_back({.level = {.mapper = "Jo"}});
    CHECK(entriesText(challenge) == "2 entries");
    challenge.phase = ChallengePhase::Results;
    CHECK(entriesText(challenge) == "No winner");
    std::ranges::for_each(challenge.entries, [](ChallengeEntry& entry) { entry.isWinner = true; });
    CHECK(entriesText(challenge) == "Winners: Mia, Jo");
}

TEST(theChallengeSaysWhatToDo) {
    CHECK(challengeHint({.phase = ChallengePhase::Mapping}, true) == "Everyone maps the same song. Join on the site.");
    CHECK(challengeHint({.phase = ChallengePhase::Voting}, true) == "Same song, different maps. Play them and vote.");
    CHECK(challengeHint({.phase = ChallengePhase::Voting}, false) == "Same song, different maps. Sign in to vote.");
    CHECK(challengeHint({.phase = ChallengePhase::Results}, true) == "Same song, different maps.");
}

TEST(withoutAChallengeThereIsNone) {
    CHECK(!currentFrom(200, R"({"challenge": null})"));
    CHECK(!currentFrom(404, ""));
}

TEST(brokenChallengeAnswersAreRefused) {
    const std::string good = challengeJson("mapping", "", "2027-01-08T00:00:00Z");
    CHECK(currentFrom(200, good)->entries.empty());
    for (const std::string& answer :
         {std::string(), std::string("<html>"), std::string("[]"), std::string("{}"), std::string(R"({"challenge": {}})"),
          good.substr(0, good.size() - 3), challengeJson("sleeping", "", "2027-01-08T00:00:00Z"), challengeJson("mapping", "", "soon"),
          challengeJson("mapping", "{}", "2027-01-08T00:00:00Z"),
          challengeJson("mapping", entryJson("ab1", "1", "null"), "2027-01-08T00:00:00Z")}) {
        CHECK_THROWS(currentFrom(200, answer), UserError);
    }
    CHECK_THROWS(currentFrom(500, good), UserError);
}

TEST(siteTimesAreRead) {
    const std::chrono::sys_seconds noon = std::chrono::sys_days(std::chrono::year(2027) / 3 / 1) + 12h;
    CHECK(parseSiteTime("2027-03-01T12:00:00Z") == noon);
    CHECK(parseSiteTime("2027-03-01T12:00:00.123Z") == noon);
    CHECK(parseSiteTime("2027-03-01T14:30:00+02:30") == noon);
    CHECK(parseSiteTime("2027-03-01T11:00:00-01:00") == noon);
    for (const char* text : {"", "2027-03-01", "2027-03-01T12:00:00", "2027-02-30T12:00:00Z", "2027-03-01T25:00:00Z",
                             "2027-03-01T12:00:00.Zx", "2027-03-01T12:00:00+2", "2027-03-01T12:00:00Zjunk"}) {
        CHECK(!parseSiteTime(text));
    }
}

TEST(theTimeLeftIsToldShortly) {
    CHECK(timeLeftText(49h) == "2 days 1 hour left");
    CHECK(timeLeftText(24h) == "1 day left");
    CHECK(timeLeftText(5h + 12min + 59s) == "5 hours 12 min left");
    CHECK(timeLeftText(1h) == "1 hour left");
    CHECK(timeLeftText(59min) == "59 min left");
    CHECK(timeLeftText(59s) == "less than 1 min left");
}

TEST(thePhaseTellsItsDeadline) {
    Challenge challenge{.mappingEndsAt = timeOf("2027-01-08T00:00:00Z"), .votingEndsAt = timeOf("2027-01-10T00:00:00Z")};
    CHECK(phaseText(challenge, timeOf("2027-01-05T00:00:00Z")) == "Mapping, 3 days left");
    CHECK(phaseText(challenge, timeOf("2027-01-08T00:00:00Z")) == "Mapping closed");
    challenge.phase = ChallengePhase::Voting;
    CHECK(phaseText(challenge, timeOf("2027-01-09T22:00:00Z")) == "Voting, 2 hours left");
    CHECK(phaseText(challenge, timeOf("2027-01-11T00:00:00Z")) == "Voting closed");
    CHECK(songText({.songName = "Test Song"}) == "Test Song");
}

TEST(theBallotOfALinkedHeadsetIsRead) {
    ChallengeServer server;
    ChallengeSite challenges(server, site);
    server.answers[ballotUrl] = {200, R"({"vote": null, "ownLevelId": "ab2"})"};
    const ChallengeBallot ballot = challenges.ballot("token", CancellationToken());
    CHECK(ballot.vote.empty() && ballot.ownLevelId == "ab2");
    CHECK(std::ranges::find(server.requests.back().headers, std::pair<std::string, std::string>("Authorization", "Bearer token")) !=
          server.requests.back().headers.end());
    for (const auto& [status, content] : {std::pair(401, ""), std::pair(404, ""), std::pair(200, "{}")}) {
        server.answers[ballotUrl] = {status, content};
        CHECK_THROWS(challenges.ballot("token", CancellationToken()), UserError);
    }
}

TEST(votesAreSentAndRefusalsKeepTheSitesWords) {
    ChallengeServer server;
    server.answers[voteUrl] = {200, R"({"vote": "ab1"})"};
    CHECK(ChallengeSite(server, site).vote("token", "ab1", CancellationToken()) == "ab1");
    CHECK(server.requests.back().body == R"({"levelId":"ab1"})");

    CHECK(refusalOfVote(403, R"({"message": "Voting is <b>over"})") == "Voting is b>over");
    CHECK(refusalOfVote(404, "") == "The site does not answer (error 404)");
    CHECK(refusalOfVote(500, "<html>") == "The site does not answer (error 500)");
    CHECK(refusalOfVote(200, "{}") == "The site's answer could not be read");
}
