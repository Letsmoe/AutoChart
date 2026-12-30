#include "autochart/friends.hpp"

#include "autochart/account_site.hpp"
#include "level_entries.hpp"
#include "site_requests.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>

namespace autochart {
namespace {

using Json = nlohmann::json;

// Up to 500 friends with a few levels each.
constexpr std::size_t maxAnswerBytes = 4'000'000;

constexpr int succeeded = 200;
constexpr int notLinked = 401;
constexpr int notFound = 404;
constexpr int conflict = 409;

HttpRequest authorized(const std::string& url, const std::string& token) {
    return {.url = url, .headers = {{"Authorization", "Bearer " + token}}, .body = ""};
}

void checkAnswer(const SiteAnswer& answer) {
    if (answer.status == notLinked) {
        throw AccountUnlinked();
    }
    if (answer.status != succeeded) {
        throwRefused(answer.status);
    }
}

// Reads the answer with the given function, whatever may be missing in it.
template <typename Reader>
auto readJson(const SiteAnswer& answer, const Reader& reader) {
    const char* begin = reinterpret_cast<const char*>(answer.content.data());
    try {
        return reader(Json::parse(begin, begin + answer.content.size()));
    } catch (const Json::exception&) {
        throw UserError("The site's answer could not be read");
    }
}

// It becomes part of an address.
bool isPlainId(const std::string& id) {
    return !id.empty() && std::ranges::all_of(id, [](unsigned char character) { return std::isalnum(character); });
}

bool hasDifficulty(const CommunityLevel& level, Difficulty difficulty) {
    return std::ranges::find(level.difficulties, difficulty, &CommunityDifficulty::difficulty) != level.difficulties.end();
}

// Empty for plays of levels that the mod cannot play.
std::optional<FriendPlay> readPlay(const Json& entry, const std::string& filesAddress) {
    std::optional<CommunityLevel> level = readListedLevel(entry.at("level"), filesAddress);
    const std::optional<Difficulty> difficulty = difficultyNamed(entry.at("difficulty").get<std::string>());
    if (!level || !difficulty || !hasDifficulty(*level, *difficulty)) {
        return std::nullopt;
    }
    FriendPlay play{
        .level = std::move(*level),
        .difficulty = *difficulty,
        .accuracy = entry.at("accuracy").get<double>(),
        .isBeingChecked = entry.at("isBeingChecked").get<bool>(),
        .ownAccuracy = std::nullopt,
        .beatsYou = entry.at("beatsYou").get<bool>(),
    };
    if (entry.contains("ownAccuracy")) {
        play.ownAccuracy = entry.at("ownAccuracy").get<double>();
    }
    return play;
}

std::vector<FriendPlay> readPlays(const Json& list, const std::string& filesAddress) {
    std::vector<FriendPlay> plays;
    for (const Json& entry : list) {
        if (std::optional<FriendPlay> play = readPlay(entry, filesAddress)) {
            plays.push_back(std::move(*play));
        }
    }
    return plays;
}

Friend readFriend(const Json& entry, const std::string& filesAddress) {
    return {
        .id = entry.at("id").get<std::string>(),
        .name = entry.at("name").get<std::string>(),
        .plays = readPlays(entry.at("plays"), filesAddress),
        .beatCount = entry.at("beatCount").get<int>(),
    };
}

FriendList readList(const Json& answer, const std::string& filesAddress) {
    FriendList list;
    for (const Json& entry : answer.at("friends")) {
        Friend person = readFriend(entry, filesAddress);
        if (isPlainId(person.id)) {
            list.friends.push_back(std::move(person));
        }
    }
    for (const Json& entry : answer.at("requests")) {
        FriendRequest request{.id = entry.at("id").get<std::string>(), .name = entry.at("name").get<std::string>()};
        if (isPlainId(request.id)) {
            list.requests.push_back(std::move(request));
        }
    }
    return list;
}

Relation relationNamed(const std::string& name) {
    if (name == "sent") {
        return Relation::Sent;
    }
    if (name == "received") {
        return Relation::Received;
    }
    if (name == "friends") {
        return Relation::Friends;
    }
    if (name == "blocked") {
        return Relation::Blocked;
    }
    return Relation::None;
}

std::vector<FoundPlayer> readPlayers(const Json& answer) {
    std::vector<FoundPlayer> players;
    for (const Json& entry : answer.at("players")) {
        FoundPlayer player{
            .id = entry.at("id").get<std::string>(),
            .name = entry.at("name").get<std::string>(),
            .relation = relationNamed(entry.at("relation").get<std::string>()),
        };
        if (isPlainId(player.id)) {
            players.push_back(std::move(player));
        }
    }
    return players;
}

const char* actionName(FriendAction action) {
    switch (action) {
        case FriendAction::Add:
            return "add";
        case FriendAction::Accept:
            return "accept";
        case FriendAction::Decline:
            return "decline";
        case FriendAction::Remove:
            return "remove";
    }
    return "";
}

std::string percent(double accuracy) {
    return accuracyText({.accuracy = accuracy});
}

// Rounded down like the precise text.
std::string wholePercent(double accuracy) {
    const std::string text = percent(accuracy);
    return text.substr(0, text.find('.')) + "%";
}

bool isSamePlay(const FriendPlay& play, const FriendPlay& other) {
    return play.level.id == other.level.id && play.difficulty == other.difficulty;
}

}

std::optional<FriendList> FriendSite::list(const std::string& token, const CancellationToken& cancellation) {
    const HttpRequest request = authorized(address + "/api/v1/headset/friends", token);
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        return std::nullopt;
    }
    checkAnswer(answer);
    return readJson(answer, [this](const Json& list) { return std::optional(readList(list, address + "/api/files/")); });
}

FriendPlays FriendSite::plays(const std::string& token, const std::string& friendId, const CancellationToken& cancellation) {
    const HttpRequest request = authorized(address + "/api/v1/headset/friends/" + friendId, token);
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        throw UserError("You are not friends any more");
    }
    checkAnswer(answer);
    const std::string filesAddress = address + "/api/files/";
    return readJson(answer, [&](const Json& lists) {
        return FriendPlays{
            .latest = readPlays(lists.at("plays"), filesAddress),
            .beatingYou = readPlays(lists.at("beatYou"), filesAddress),
        };
    });
}

std::vector<FoundPlayer> FriendSite::find(const std::string& token, const std::string& name, const CancellationToken& cancellation) {
    const HttpRequest request = authorized(address + "/api/v1/headset/players?name=" + urlEncoded(name), token);
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    checkAnswer(answer);
    return readJson(answer, readPlayers);
}

Relation FriendSite::act(const std::string& token, const std::string& playerId, FriendAction action,
                         const CancellationToken& cancellation) {
    HttpRequest request = authorized(address + "/api/v1/headset/friends/" + playerId, token);
    request.headers.emplace_back("Content-Type", "application/json");
    request.body = Json{{"action", actionName(action)}}.dump();
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        throw UserError("That is not possible any more");
    }
    if (answer.status == conflict) {
        throw UserError("Not possible right now. See " + siteName() + "/friends");
    }
    checkAnswer(answer);
    return readJson(answer, [](const Json& state) { return relationNamed(state.at("relation").get<std::string>()); });
}

std::vector<FriendPlay> shownPlays(const FriendPlays& plays) {
    std::vector<FriendPlay> shown = plays.beatingYou;
    for (const FriendPlay& play : plays.latest) {
        if (std::ranges::none_of(shown, [&play](const FriendPlay& other) { return isSamePlay(play, other); })) {
            shown.push_back(play);
        }
    }
    return shown;
}

std::string friendPlayText(const FriendPlay& play, const std::string& friendName) {
    const bool areClose = play.ownAccuracy && wholePercent(play.accuracy) == wholePercent(*play.ownAccuracy);
    auto* format = wholePercent;
    if (areClose) {
        format = percent;
    }
    std::string text = std::string(difficultyLabel(play.difficulty)) + ": " + friendName + " " + format(play.accuracy);
    if (play.ownAccuracy) {
        text += ", you " + format(*play.ownAccuracy);
    }
    if (play.isBeingChecked) {
        text += ", being checked";
    }
    return text;
}

std::string friendText(const Friend& person) {
    if (person.beatCount == 1) {
        return "Beats you on 1 score";
    }
    if (person.beatCount > 1) {
        return "Beats you on " + std::to_string(person.beatCount) + " scores";
    }
    if (person.plays.empty()) {
        return "No scores yet";
    }
    const FriendPlay& latest = person.plays.front();
    return percent(latest.accuracy) + " on " + latest.level.title;
}

std::string relationText(Relation relation) {
    switch (relation) {
        case Relation::Sent:
            return "Request sent";
        case Relation::Received:
            return "Wants to be your friend";
        case Relation::Friends:
            return "Your friend";
        case Relation::Blocked:
            return "You have blocked this player";
        case Relation::None:
            break;
    }
    return "";
}

}
