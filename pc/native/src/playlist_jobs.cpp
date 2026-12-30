#include "autochart/errors.hpp"
#include "autochart/level_charts.hpp"
#include "feature_jobs.hpp"
#include "level_content.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

namespace autochart::pc {
namespace {

Json playlistContent(const Playlist& playlist) {
    Json levels = Json::array();
    for (const CommunityLevel& level : playlist.levels) {
        levels.push_back(contentOf(level));
    }
    return {{"id", playlist.id},       {"title", playlist.title}, {"description", playlist.description},
            {"owner", playlist.owner}, {"levels", levels},        {"countText", levelCountText(playlist.levels.size())}};
}

Json chartsOf(const std::filesystem::path& folder) {
    Json charts = Json::array();
    for (const LevelChart& chart : readLevelCharts(folder)) {
        charts.push_back({{"difficulty", difficultyName(chart.difficulty)}, {"notes", chart.noteCount}});
    }
    return charts;
}

// A workout needs no suggestions, so a failure only leaves them out.
void addSuggestions(Json& answer, const Json& request, const CancellationToken& cancellation) {
    const std::string token = tokenIn(request);
    if (token.empty()) {
        return;
    }
    WindowsHttpClient client;
    std::optional<Suggestions> found;
    try {
        found = AccountSite(client, siteAddress(request)).suggestions(token, cancellation);
    } catch (const AccountUnlinked&) {
        answer["isUnlinked"] = true;
    } catch (const UserError&) {
        return;
    }
    if (!found) {
        return;
    }
    if (found->stars) {
        answer["stars"] = *found->stars;
    }
    for (const SuggestedChart& suggested : found->charts) {
        answer["suggestions"].push_back(
            {{"level", contentOf(suggested.level)}, {"difficulty", difficultyName(suggested.difficulty)}, {"stars", suggested.stars}});
    }
}

}

JobAnswer loadPlaylists(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    return answerOfAccount([&] {
        WindowsHttpClient client;
        const auto playlists = AccountSite(client, siteAddress(request)).playlists(tokenIn(request), cancellation);
        Json contents = Json::array();
        for (const Playlist& playlist : playlists.value_or(std::vector<Playlist>{})) {
            rememberInstalled(request, playlist.levels);
            contents.push_back(playlistContent(playlist));
        }
        return Json{{"playlists", contents}};
    });
}

JobAnswer lookForWorkout(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    Json answer{{"isUnlinked", false}, {"suggestions", Json::array()}, {"charts", Json::array()}};
    addSuggestions(answer, request, cancellation);
    for (const Json& folder : request.at("levels")) {
        cancellation.throwIfCancelled();
        answer["charts"].push_back(chartsOf(utf8Path(folder.get<std::string>())));
    }
    return {.content = std::move(answer)};
}

}
