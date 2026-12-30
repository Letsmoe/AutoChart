#include "feature_jobs.hpp"
#include "level_choices.hpp"
#include "level_content.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

namespace autochart::pc {
namespace {

Json contentOf(const RaceOpponent& opponent) {
    Json content{{"playId", opponent.playId},
                 {"name", opponent.playerName},
                 {"accuracyText", accuracyText({.accuracy = opponent.accuracy})},
                 {"linkCode", opponent.linkCode}};
    if (opponent.scoreToBeat) {
        content["scoreToBeat"] = *opponent.scoreToBeat;
    }
    return content;
}

Json contentOf(const std::vector<RaceOpponent>& opponents) {
    Json contents = Json::array();
    for (const RaceOpponent& opponent : opponents) {
        contents.push_back(contentOf(opponent));
    }
    return contents;
}

// A dare's play may not be on the leaderboard any more, so it comes through its link.
PlayRecording fetchReplay(CommunitySite& site, const Json& request, const CancellationToken& cancellation) {
    const std::string linkCode = request.at("linkCode").get<std::string>();
    if (linkCode.empty()) {
        return site.replay(request.at("playId").get<std::string>(), tokenIn(request), cancellation);
    }
    return site.dareReplay(linkCode, tokenIn(request), cancellation);
}

bool isOfLevel(const PlayRecording& recording, const Json& request) {
    return recording.levelHash == request.at("levelHash").get<std::string>() && recording.characteristic == "Standard" &&
           recording.difficulty == request.at("difficulty").get<std::string>();
}

}

JobAnswer loadRaceChoices(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    CommunitySite site(client, siteAddress(request));
    const CommunityLevel level{.id = request.at("level").get<std::string>()};
    const RaceChoices choices = site.raceChoices(level, levelSettings(request).difficulty, tokenIn(request), cancellation);
    Json content{{"friends", contentOf(choices.friends)}, {"others", contentOf(choices.others)}};
    if (choices.own) {
        content["own"] = contentOf(*choices.own);
    }
    return {.content = content};
}

// What asking again will not change is an answer, unlike a failure.
JobAnswer loadReplay(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    CommunitySite site(client, siteAddress(request));
    try {
        const auto recording = std::make_shared<const PlayRecording>(fetchReplay(site, request, cancellation));
        if (!isOfLevel(*recording, request)) {
            return {.content = {{"refusal", "The replay is of another level"}}};
        }
        return {.recording = recording};
    } catch (const ReplayGone& gone) {
        return {.content = {{"refusal", gone.what()}}};
    }
}

JobAnswer loadSentDare(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    return answerOfAccount([&] {
        WindowsHttpClient client;
        const std::optional<SentDare> sent = CommunitySite(client, siteAddress(request)).sentDare(tokenIn(request), cancellation);
        if (!sent) {
            return Json::object();
        }
        rememberInstalled(request, std::span(&sent->level, 1));
        return Json{{"level", contentOf(sent->level)},
                    {"difficulty", difficultyName(sent->difficulty)},
                    {"opponent", contentOf(sent->opponent)},
                    {"sentAt", sent->sentAt}};
    });
}

JobAnswer makeDareLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    CommunitySite site(client, siteAddress(request));
    return {.content = {{"address", site.makeScoreLink(request.at("playId").get<std::string>(), tokenIn(request), cancellation)}}};
}

}
