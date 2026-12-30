#include "community_jobs.hpp"

#include "autochart/errors.hpp"
#include "level_choices.hpp"
#include "level_content.hpp"
#include "level_publishing.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

namespace autochart::pc {
namespace {

Json contentOf(const BoardPlace& place) {
    return {{"place", place.place}, {"player", placeText(place)}, {"score", accuracyText(place)}};
}

// A missing cover is no reason to stop.
bool loadCover(CommunitySite& site, const Json& entry, const CancellationToken& cancellation) {
    const std::filesystem::path cover = pathIn(entry, "cover");
    std::filesystem::create_directories(cover.parent_path());
    try {
        site.downloadCover({.coverUrl = entry.at("url").get<std::string>()}, cover, cancellation);
        return true;
    } catch (const UserError&) {
        return false;
    }
}

}

JobAnswer searchCommunity(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    CommunitySite site(client, siteAddress(request));
    const CommunityPage page = site.search(request.at("query").get<std::string>(), request.at("page").get<int>(), cancellation);
    rememberInstalled(request, page.levels);
    Json levels = Json::array();
    for (const CommunityLevel& level : page.levels) {
        levels.push_back(contentOf(level));
    }
    return {.content = {{"levels", levels}, {"hasMore", page.hasMore}}, .samples = {}};
}

JobAnswer loadCommunityCovers(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    CommunitySite site(client, siteAddress(request));
    Json loaded = Json::array();
    for (const Json& entry : request.at("covers")) {
        loaded.push_back(loadCover(site, entry, cancellation));
    }
    return {.content = {{"loaded", loaded}}, .samples = {}};
}

JobAnswer installCommunityLevel(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    WindowsHttpClient client;
    CommunitySite site(client, siteAddress(request));
    const CommunityLevel level = levelIn(request.at("level"));
    const std::filesystem::path temporary = pathIn(request, "temporaryFolder");
    std::filesystem::remove_all(temporary);
    std::filesystem::create_directories(temporary.parent_path());
    site.downloadLevel(level, temporary, cancellation, [&](double fraction) { reportProgress("Downloading", fraction); });
    const std::filesystem::path folder = publishLevelAnywhere(temporary, pathIn(request, "levelsFolder"), communityFolderName(level));
    rememberLevel(pathIn(request, "versions"), level);
    return {.content = {{"folder", utf8Text(folder)}}, .samples = {}};
}

JobAnswer loadLeaderboard(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    CommunitySite site(client, siteAddress(request));
    const CommunityLevel level{.id = request.at("level").get<std::string>()};
    const LevelBoard board = site.board(level, levelSettings(request).difficulty, request.value("token", ""), cancellation,
                                        request.value("isAmongFriends", false));
    Json places = Json::array();
    for (const BoardPlace& place : board.places) {
        places.push_back(contentOf(place));
    }
    Json content{{"stars", board.stars}, {"places", places}};
    if (board.own) {
        content["own"] = contentOf(*board.own);
    }
    return {.content = content, .samples = {}};
}

}
