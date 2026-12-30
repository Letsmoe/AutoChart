#include "autochart/challenge.hpp"

#include "autochart/errors.hpp"
#include "level_entries.hpp"
#include "site_requests.hpp"

#include <algorithm>
#include <regex>

namespace autochart {
namespace {

using Json = nlohmann::json;

constexpr std::size_t maxAnswerBytes = 2'000'000;

constexpr int succeeded = 200;
constexpr int notFound = 404;

HttpRequest requestFor(const std::string& url, const std::string& token) {
    HttpRequest request{.url = url, .headers = {}, .body = ""};
    if (!token.empty()) {
        request.headers.emplace_back("Authorization", "Bearer " + token);
    }
    return request;
}

Json parsed(const SiteAnswer& answer) {
    const char* begin = reinterpret_cast<const char*>(answer.content.data());
    return Json::parse(begin, begin + answer.content.size());
}

// Reads the answer with the given function, whatever may be missing in it.
template <typename Reader>
auto readAnswer(const SiteAnswer& answer, const Reader& reader) {
    try {
        return reader(parsed(answer));
    } catch (const Json::exception&) {
        throw UserError("The site's answer could not be read");
    }
}

std::string textOrNothing(const Json& value) {
    if (value.is_null()) {
        return "";
    }
    return value.get<std::string>();
}

ChallengePhase readPhase(const std::string& name) {
    if (name == "mapping") {
        return ChallengePhase::Mapping;
    }
    if (name == "voting") {
        return ChallengePhase::Voting;
    }
    if (name == "results") {
        return ChallengePhase::Results;
    }
    throw UserError("The site's answer could not be read");
}

std::chrono::sys_seconds readTime(const Json& value) {
    const std::optional<std::chrono::sys_seconds> time = parseSiteTime(value.get<std::string>());
    if (!time) {
        throw UserError("The site's answer could not be read");
    }
    return *time;
}

std::vector<ChallengeEntry> readEntries(const Json& list, const std::string& filesAddress) {
    std::vector<ChallengeEntry> entries;
    for (const Json& value : list) {
        std::optional<CommunityLevel> level = readListedLevel(value, filesAddress);
        if (!level) {
            continue;
        }
        ChallengeEntry entry{.level = std::move(*level), .isWinner = value.at("winner").get<bool>(), .votes = std::nullopt};
        if (!value.at("votes").is_null()) {
            entry.votes = value.at("votes").get<int>();
        }
        entries.push_back(std::move(entry));
    }
    return entries;
}

std::optional<Challenge> readChallenge(const Json& answer, const std::string& filesAddress) {
    const Json& value = answer.at("challenge");
    if (value.is_null()) {
        return std::nullopt;
    }
    if (!value.at("entries").is_array()) {
        throw UserError("The site's answer could not be read");
    }
    return Challenge{
        .title = value.at("title").get<std::string>(),
        .phase = readPhase(value.at("phase").get<std::string>()),
        .songName = value.at("songName").get<std::string>(),
        .songAuthorName = value.at("songAuthorName").get<std::string>(),
        .songLicence = value.at("songLicence").get<std::string>(),
        .mappingEndsAt = readTime(value.at("mappingEndsAt")),
        .votingEndsAt = readTime(value.at("votingEndsAt")),
        .entries = readEntries(value.at("entries"), filesAddress),
    };
}

// The message of a refusal, without what the game's texts would take as markup.
std::string refusalMessage(const SiteAnswer& answer) {
    try {
        std::string message = parsed(answer).at("message").get<std::string>();
        std::erase(message, '<');
        return message;
    } catch (const Json::exception&) {
        return "";
    }
}

[[noreturn]] void throwVoteRefused(const SiteAnswer& answer) {
    const std::string message = refusalMessage(answer);
    if (message.empty()) {
        throwRefused(answer.status);
    }
    throw UserError(message);
}

std::string countText(long long count, const std::string& unit) {
    const std::string text = std::to_string(count) + " " + unit;
    if (count == 1) {
        return text;
    }
    return text + "s";
}

std::string twoUnits(const std::string& larger, long long rest, const std::string& unit) {
    if (rest == 0) {
        return larger + " left";
    }
    return larger + " " + countText(rest, unit) + " left";
}

std::string deadlineText(const std::string& phase, std::chrono::sys_seconds end, std::chrono::sys_seconds now) {
    if (end <= now) {
        return phase + " closed";
    }
    return phase + ", " + timeLeftText(end - now);
}

std::string winnersText(const std::vector<ChallengeEntry>& entries) {
    std::string names;
    int count = 0;
    for (const ChallengeEntry& entry : entries) {
        if (!entry.isWinner) {
            continue;
        }
        if (count > 0) {
            names += ", ";
        }
        names += entry.level.mapper;
        count++;
    }
    if (count == 0) {
        return "No winner";
    }
    if (count == 1) {
        return "Winner: " + names;
    }
    return "Winners: " + names;
}

// The zone is "Z" or such as "+02:00".
std::chrono::minutes zoneOffset(const std::string& zone) {
    if (zone == "Z") {
        return std::chrono::minutes(0);
    }
    const std::chrono::minutes offset = std::chrono::hours(std::stoi(zone.substr(1, 2))) + std::chrono::minutes(std::stoi(zone.substr(4)));
    if (zone.front() == '-') {
        return -offset;
    }
    return offset;
}

}

std::optional<Challenge> ChallengeSite::current(const CancellationToken& cancellation) {
    const SiteAnswer answer = askSite(client, requestFor(address + "/api/v1/challenge", ""), maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        return std::nullopt;
    }
    if (answer.status != succeeded) {
        throwRefused(answer.status);
    }
    return readAnswer(answer, [this](const Json& value) { return readChallenge(value, address + "/api/files/"); });
}

ChallengeBallot ChallengeSite::ballot(const std::string& token, const CancellationToken& cancellation) {
    const SiteAnswer answer = askSite(client, requestFor(address + "/api/v1/headset/challenge", token), maxAnswerBytes, cancellation);
    if (answer.status != succeeded) {
        throwRefused(answer.status);
    }
    return readAnswer(answer, [](const Json& value) {
        return ChallengeBallot{.vote = textOrNothing(value.at("vote")), .ownLevelId = textOrNothing(value.at("ownLevelId"))};
    });
}

std::string ChallengeSite::vote(const std::string& token, const std::string& levelId, const CancellationToken& cancellation) {
    HttpRequest request = requestFor(address + "/api/v1/headset/challenge/vote", token);
    request.headers.emplace_back("Content-Type", "application/json");
    request.body = Json{{"levelId", levelId}}.dump();
    request.keepsRefusalBody = true;
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status != succeeded) {
        throwVoteRefused(answer);
    }
    return readAnswer(answer, [](const Json& value) { return value.at("vote").get<std::string>(); });
}

std::optional<std::chrono::sys_seconds> parseSiteTime(const std::string& text) {
    // Year, month, day, hour, minute, second and zone; fractions of a second are dropped.
    static const std::regex pattern(R"((\d{4})-(\d\d)-(\d\d)T(\d\d):(\d\d):(\d\d)(?:\.\d+)?(Z|[+-]\d\d:\d\d))");
    std::smatch parts;
    if (!std::regex_match(text, parts, pattern)) {
        return std::nullopt;
    }
    const auto number = [&parts](std::size_t index) { return std::stoi(parts[index].str()); };
    const std::chrono::year_month_day date{std::chrono::year(number(1)), std::chrono::month(number(2)), std::chrono::day(number(3))};
    if (!date.ok() || number(4) > 23 || number(5) > 59 || number(6) > 60) {
        return std::nullopt;
    }
    const std::chrono::sys_seconds local =
        std::chrono::sys_days(date) + std::chrono::hours(number(4)) + std::chrono::minutes(number(5)) + std::chrono::seconds(number(6));
    return local - zoneOffset(parts[7].str());
}

std::string timeLeftText(std::chrono::seconds left) {
    const long long minutes = std::chrono::duration_cast<std::chrono::minutes>(left).count();
    const long long hours = minutes / 60;
    const long long days = hours / 24;
    if (days > 0) {
        return twoUnits(countText(days, "day"), hours % 24, "hour");
    }
    if (hours > 0 && minutes % 60 == 0) {
        return countText(hours, "hour") + " left";
    }
    if (hours > 0) {
        return countText(hours, "hour") + " " + std::to_string(minutes % 60) + " min left";
    }
    if (minutes > 0) {
        return std::to_string(minutes) + " min left";
    }
    return "less than 1 min left";
}

std::string phaseText(const Challenge& challenge, std::chrono::sys_seconds now) {
    switch (challenge.phase) {
        case ChallengePhase::Mapping:
            return deadlineText("Mapping", challenge.mappingEndsAt, now);
        case ChallengePhase::Voting:
            return deadlineText("Voting", challenge.votingEndsAt, now);
        case ChallengePhase::Results:
            break;
    }
    return "Results";
}

std::string songText(const Challenge& challenge) {
    if (challenge.songAuthorName.empty()) {
        return challenge.songName;
    }
    return challenge.songName + " by " + challenge.songAuthorName;
}

std::string entriesText(const Challenge& challenge) {
    if (challenge.phase == ChallengePhase::Results) {
        return winnersText(challenge.entries);
    }
    if (challenge.entries.empty()) {
        return "No entries yet";
    }
    if (challenge.entries.size() == 1) {
        return "1 entry";
    }
    return std::to_string(challenge.entries.size()) + " entries";
}

std::string challengeHint(const Challenge& challenge, bool isLinked) {
    if (challenge.phase == ChallengePhase::Mapping) {
        return "Everyone maps the same song. Join on the site.";
    }
    if (challenge.phase == ChallengePhase::Results) {
        return "Same song, different maps.";
    }
    if (!isLinked) {
        return "Same song, different maps. Sign in to vote.";
    }
    return "Same song, different maps. Play them and vote.";
}

std::string entryText(const ChallengeEntry& entry) {
    if (entry.isWinner && entry.votes) {
        return "Winner, " + countText(*entry.votes, "vote");
    }
    if (entry.isWinner) {
        return "Winner";
    }
    if (entry.votes) {
        return countText(*entry.votes, "vote");
    }
    return "";
}

}
