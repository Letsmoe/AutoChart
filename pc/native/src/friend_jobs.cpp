#include "autochart/friends.hpp"

#include "autochart/player_picture.hpp"
#include "feature_jobs.hpp"
#include "level_content.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace autochart::pc {
namespace {

constexpr std::array<std::pair<Relation, const char*>, 5> relationNames{{{Relation::None, "None"},
                                                                         {Relation::Sent, "Sent"},
                                                                         {Relation::Received, "Received"},
                                                                         {Relation::Friends, "Friends"},
                                                                         {Relation::Blocked, "Blocked"}}};
constexpr std::array<std::pair<FriendAction, const char*>, 4> actionNames{
    {{FriendAction::Add, "Add"}, {FriendAction::Accept, "Accept"}, {FriendAction::Decline, "Decline"}, {FriendAction::Remove, "Remove"}}};

const char* nameOf(Relation relation) {
    return std::ranges::find(relationNames, relation, &std::pair<Relation, const char*>::first)->second;
}

FriendAction actionIn(const Json& request) {
    const std::string name = request.at("action").get<std::string>();
    const auto found = std::ranges::find_if(actionNames, [&](const auto& entry) { return entry.second == name; });
    if (found == actionNames.end()) {
        throw UserError("Friends cannot be asked to " + name + ".");
    }
    return found->first;
}

// The person's name, and what stands for them in lists.
Json personContent(const std::string& id, const std::string& name) {
    const PlayerPicture picture = playerPicture(name, id);
    return {{"id", id}, {"name", name}, {"letter", static_cast<std::uint32_t>(picture.letter)}, {"color", picture.color}};
}

Json playContent(const FriendPlay& play, const std::string& friendName) {
    return {{"level", contentOf(play.level)},
            {"difficulty", difficultyName(play.difficulty)},
            {"text", friendPlayText(play, friendName)},
            {"beatsYou", play.beatsYou}};
}

Json listContent(const FriendList& list) {
    Json friends = Json::array();
    for (const Friend& person : list.friends) {
        Json content = personContent(person.id, person.name);
        content["text"] = friendText(person);
        friends.push_back(content);
    }
    Json requests = Json::array();
    for (const FriendRequest& asked : list.requests) {
        requests.push_back(personContent(asked.id, asked.name));
    }
    return {{"friends", friends}, {"requests", requests}};
}

void rememberPlayed(const Json& request, const std::vector<FriendPlay>& plays) {
    std::vector<CommunityLevel> levels;
    for (const FriendPlay& play : plays) {
        levels.push_back(play.level);
    }
    rememberInstalled(request, levels);
}

}

JobAnswer listFriends(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    return answerOfAccount([&] {
        WindowsHttpClient client;
        const std::optional<FriendList> list = FriendSite(client, siteAddress(request)).list(tokenIn(request), cancellation);
        Json answer = listContent(list.value_or(FriendList{}));
        answer["isOffered"] = list.has_value();
        return answer;
    });
}

JobAnswer loadFriendPlays(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    return answerOfAccount([&] {
        WindowsHttpClient client;
        FriendSite site(client, siteAddress(request));
        const std::vector<FriendPlay> plays =
            shownPlays(site.plays(tokenIn(request), request.at("friend").get<std::string>(), cancellation));
        rememberPlayed(request, plays);
        const std::string friendName = request.at("name").get<std::string>();
        Json contents = Json::array();
        for (const FriendPlay& play : plays) {
            contents.push_back(playContent(play, friendName));
        }
        return Json{{"plays", contents}};
    });
}

JobAnswer findPlayers(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    return answerOfAccount([&] {
        WindowsHttpClient client;
        FriendSite site(client, siteAddress(request));
        Json players = Json::array();
        for (const FoundPlayer& player : site.find(tokenIn(request), request.at("name").get<std::string>(), cancellation)) {
            Json content = personContent(player.id, player.name);
            content["relation"] = nameOf(player.relation);
            content["relationText"] = relationText(player.relation);
            players.push_back(content);
        }
        return Json{{"players", players}};
    });
}

JobAnswer actOnFriend(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    return answerOfAccount([&] {
        WindowsHttpClient client;
        FriendSite site(client, siteAddress(request));
        const Relation relation = site.act(tokenIn(request), request.at("player").get<std::string>(), actionIn(request), cancellation);
        return Json{{"relation", nameOf(relation)}};
    });
}

}
