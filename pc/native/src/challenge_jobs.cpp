#include "autochart/challenge.hpp"
#include "feature_jobs.hpp"
#include "level_content.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

namespace autochart::pc {
namespace {

// The song's licence in the words of the other levels'.
std::string licenceOf(const Challenge& challenge) {
    return licenceText({.songLicence = challenge.songLicence});
}

Json challengeContent(const Challenge& challenge, bool isLinked) {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    Json entries = Json::array();
    for (const ChallengeEntry& entry : challenge.entries) {
        entries.push_back({{"level", contentOf(entry.level)}, {"text", entryText(entry)}});
    }
    return {{"title", challenge.title},
            {"isVoting", challenge.phase == ChallengePhase::Voting},
            {"phaseText", phaseText(challenge, now)},
            {"songText", songText(challenge)},
            {"licenceText", licenceOf(challenge)},
            {"entriesText", entriesText(challenge)},
            {"hint", challengeHint(challenge, isLinked)},
            {"entries", entries}};
}

void rememberEntries(const Json& request, const Challenge& challenge) {
    std::vector<CommunityLevel> levels;
    for (const ChallengeEntry& entry : challenge.entries) {
        levels.push_back(entry.level);
    }
    rememberInstalled(request, levels);
}

// Without a ballot there is only nothing to vote with.
void addBallot(Json& answer, ChallengeSite& site, const std::string& token, const CancellationToken& cancellation) {
    try {
        const ChallengeBallot ballot = site.ballot(token, cancellation);
        answer["ballot"] = {{"vote", ballot.vote}, {"ownLevel", ballot.ownLevelId}};
    } catch (const UserError&) {
        return;
    }
}

}

JobAnswer loadChallenge(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    ChallengeSite site(client, siteAddress(request));
    const std::optional<Challenge> challenge = site.current(cancellation);
    Json answer = Json::object();
    if (!challenge) {
        return {.content = answer};
    }
    rememberEntries(request, *challenge);
    const std::string token = tokenIn(request);
    answer["challenge"] = challengeContent(*challenge, !token.empty());
    if (challenge->phase == ChallengePhase::Voting && !token.empty()) {
        addBallot(answer, site, token, cancellation);
    }
    return {.content = answer};
}

JobAnswer voteInChallenge(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    ChallengeSite site(client, siteAddress(request));
    return {.content = {{"vote", site.vote(tokenIn(request), request.at("level").get<std::string>(), cancellation)}}};
}

}
