#include "autochart/account_site.hpp"

#include "autochart/sha256.hpp"
#include "level_entries.hpp"
#include "site_requests.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <string_view>
#include <utility>

namespace autochart {
namespace {

using Json = nlohmann::json;
using Headers = std::vector<std::pair<std::string, std::string>>;

constexpr std::size_t maxAnswerBytes = 1'000'000;
// Up to 20 playlists of 100 levels each.
constexpr std::size_t maxPlaylistBytes = 8'000'000;
// The site's own levels may be larger than those it takes from headsets.
constexpr std::size_t maxLevelDownloadBytes = 60'000'000;

constexpr int notLinked = 401;
constexpr int notFound = 404;
constexpr int conflict = 409;
constexpr int expired = 410;
constexpr int tooLarge = 413;
constexpr int noSong = 422;
constexpr int tooEarly = 425;
constexpr int blocked = 451;
constexpr int accountIsFull = 507;

bool isSuccess(int status) {
    return status >= 200 && status < 300;
}

Headers withToken(const std::string& token) {
    return {{"Authorization", "Bearer " + token}};
}

// Without a type Android would call the body a web form, which the site refuses from elsewhere.
Headers withType(Headers headers, const std::string& contentType) {
    headers.emplace_back("Content-Type", contentType);
    return headers;
}

HttpRequest jsonRequest(const std::string& url, const Json& body, const Headers& headers = {}) {
    return {.url = url, .headers = withType(headers, "application/json"), .body = body.dump()};
}

void checkAnswer(const SiteAnswer& answer) {
    if (answer.status == notLinked) {
        throw AccountUnlinked();
    }
    if (!isSuccess(answer.status)) {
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

bool isUsable(const AccountSong& song) {
    constexpr std::array<std::string_view, 5> extensions{".mp3", ".ogg", ".flac", ".wav", ".m4a"};
    return isPlainId(song.id) && song.bytes <= maxAccountSongBytes && std::ranges::find(extensions, song.extension) != extensions.end();
}

std::vector<AccountSong> readSongs(const Json& answer) {
    std::vector<AccountSong> songs;
    for (const Json& entry : answer.at("songs")) {
        AccountSong song{
            .id = entry.at("id").get<std::string>(),
            .name = entry.at("name").get<std::string>(),
            .extension = entry.at("extension").get<std::string>(),
            .bytes = entry.at("bytes").get<std::uintmax_t>(),
            .sha256 = entry.at("sha256").get<std::string>(),
        };
        if (isUsable(song)) {
            songs.push_back(std::move(song));
        }
    }
    return songs;
}

LevelList readLevels(const Json& answer) {
    LevelList list{.accountId = answer.at("accountId").get<std::string>(), .levels = {}};
    // It becomes part of a file name.
    if (!isPlainId(list.accountId)) {
        throw UserError("The site's answer could not be read");
    }
    for (const Json& entry : answer.at("levels")) {
        ListedLevel level{
            .id = entry.at("id").get<std::string>(),
            .revision = entry.at("revision").get<int>(),
            .songName = entry.at("songName").get<std::string>(),
            .songAuthorName = entry.at("songAuthorName").get<std::string>(),
            .hasSong = entry.at("hasSong").get<bool>(),
        };
        if (isPlainId(level.id) && level.revision > 0) {
            list.levels.push_back(std::move(level));
        }
    }
    return list;
}

void addSuggestion(const Json& entry, const std::string& filesAddress, std::vector<SuggestedChart>& charts) {
    const std::optional<CommunityLevel> level = readListedLevel(entry.at("level"), filesAddress);
    if (!level || entry.at("characteristic") != "Standard") {
        return;
    }
    const std::string name = entry.at("difficulty").get<std::string>();
    const auto listed = std::ranges::find_if(
        level->difficulties, [&](const CommunityDifficulty& candidate) { return difficultyName(candidate.difficulty) == name; });
    if (listed != level->difficulties.end()) {
        charts.push_back({*level, listed->difficulty, entry.at("stars").get<double>()});
    }
}

Suggestions readSuggestions(const Json& content, const std::string& filesAddress) {
    Suggestions suggestions;
    if (content.contains("stars")) {
        suggestions.stars = content.at("stars").get<double>();
    }
    for (const Json& entry : content.at("suggestions")) {
        addSuggestion(entry, filesAddress, suggestions.charts);
    }
    return suggestions;
}

Playlist readPlaylist(const Json& entry, const std::string& filesAddress) {
    Playlist playlist{
        .id = entry.at("id").get<std::string>(),
        .title = entry.at("title").get<std::string>(),
        .description = entry.at("description").get<std::string>(),
        .owner = entry.at("owner").get<std::string>(),
        .levels = {},
    };
    for (const Json& listed : entry.at("levels")) {
        if (std::optional<CommunityLevel> level = readListedLevel(listed, filesAddress)) {
            playlist.levels.push_back(std::move(*level));
        }
    }
    return playlist;
}

}

HeadsetLink AccountSite::startLink(const CancellationToken& cancellation) {
    const SiteAnswer answer = askSite(client, jsonRequest(address + "/api/v1/headset-links", Json::object()), maxAnswerBytes, cancellation);
    checkAnswer(answer);
    return readJson(answer, [](const Json& link) {
        return HeadsetLink{
            .code = link.at("code").get<std::string>(),
            .secret = link.at("secret").get<std::string>(),
            .secondsToEnter = link.at("expiresInSeconds").get<int>(),
            .secondsBetweenQuestions = std::max(2, link.at("pollSeconds").get<int>()),
        };
    });
}

std::optional<LinkedAccount> AccountSite::claimLink(const HeadsetLink& link, const CancellationToken& cancellation) {
    const SiteAnswer answer =
        askSite(client, jsonRequest(address + "/api/v1/headset-links/claim", {{"secret", link.secret}}), maxAnswerBytes, cancellation);
    if (answer.status == expired) {
        throw UserError("The code has expired. Try again");
    }
    checkAnswer(answer);
    return readJson(answer, [](const Json& account) -> std::optional<LinkedAccount> {
        if (!account.contains("token")) {
            return std::nullopt;
        }
        return LinkedAccount{.token = account.at("token").get<std::string>(), .name = account.at("accountName").get<std::string>()};
    });
}

std::vector<AccountSong> AccountSite::songs(const std::string& token, const CancellationToken& cancellation) {
    const SiteAnswer answer =
        askSite(client, {.url = address + "/api/v1/headset", .headers = withToken(token), .body = ""}, maxAnswerBytes, cancellation);
    checkAnswer(answer);
    return readJson(answer, readSongs);
}

std::optional<std::vector<std::byte>> AccountSite::download(const std::string& token, const AccountSong& song,
                                                            const CancellationToken& cancellation) {
    const std::string url = address + "/api/v1/headset/songs/" + song.id;
    SiteAnswer answer = askSite(client, {.url = url, .headers = withToken(token), .body = ""}, maxAccountSongBytes, cancellation);
    if (answer.status == blocked || answer.status == notFound) {
        return std::nullopt;
    }
    checkAnswer(answer);
    if (sha256(answer.content) != song.sha256) {
        throw UserError("The download is damaged. Try again");
    }
    return std::move(answer.content);
}

UploadResult AccountSite::upload(const std::string& token, const std::string& fileName, std::string content,
                                 const CancellationToken& cancellation) {
    const HttpRequest request{
        .url = address + "/api/v1/headset/songs?name=" + urlEncoded(fileName),
        .headers = withType(withToken(token), "application/octet-stream"),
        .body = std::move(content),
    };
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == accountIsFull) {
        return UploadResult::AccountIsFull;
    }
    if (answer.status == noSong || answer.status == tooLarge || answer.status == blocked) {
        return UploadResult::Refused;
    }
    checkAnswer(answer);
    return UploadResult::Saved;
}

void AccountSite::unlink(const std::string& token, const CancellationToken& cancellation) {
    const HttpRequest request = jsonRequest(address + "/api/v1/headset/unlink", Json::object(), withToken(token));
    checkAnswer(askSite(client, request, maxAnswerBytes, cancellation));
}

std::optional<Suggestions> AccountSite::suggestions(const std::string& token, const CancellationToken& cancellation) {
    const HttpRequest request{.url = address + "/api/v1/headset/suggestions", .headers = withToken(token), .body = ""};
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        return std::nullopt;
    }
    checkAnswer(answer);
    const std::string filesAddress = address + "/api/files/";
    return readJson(answer, [&](const Json& content) -> std::optional<Suggestions> {
        if (!content.at("enabled").get<bool>()) {
            return std::nullopt;
        }
        return readSuggestions(content, filesAddress);
    });
}

std::optional<std::vector<Playlist>> AccountSite::playlists(const std::string& token, const CancellationToken& cancellation) {
    const HttpRequest request{.url = address + "/api/v1/headset/playlists", .headers = withToken(token), .body = ""};
    const SiteAnswer answer = askSite(client, request, maxPlaylistBytes, cancellation);
    if (answer.status == notFound) {
        return std::nullopt;
    }
    checkAnswer(answer);
    const std::string filesAddress = address + "/api/files/";
    return readJson(answer, [&](const Json& list) {
        std::vector<Playlist> playlists;
        for (const Json& entry : list.at("playlists")) {
            playlists.push_back(readPlaylist(entry, filesAddress));
        }
        return std::optional(std::move(playlists));
    });
}

std::optional<LevelList> AccountSite::levels(const std::string& token, const CancellationToken& cancellation) {
    const HttpRequest request{.url = address + "/api/v1/headset/levels", .headers = withToken(token), .body = ""};
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        return std::nullopt;
    }
    checkAnswer(answer);
    return readJson(answer, readLevels);
}

std::optional<std::vector<std::byte>> AccountSite::downloadLevel(const std::string& token, const std::string& id,
                                                                 const CancellationToken& cancellation) {
    const std::string url = address + "/api/v1/headset/levels/" + id;
    SiteAnswer answer = askSite(client, {.url = url, .headers = withToken(token), .body = ""}, maxLevelDownloadBytes, cancellation);
    if (answer.status == blocked || answer.status == notFound) {
        return std::nullopt;
    }
    checkAnswer(answer);
    return std::move(answer.content);
}

LevelUpload AccountSite::saveLevel(const std::string& token, const std::string& id, int basedOn, std::string archive,
                                   const CancellationToken& cancellation) {
    const HttpRequest request{
        .url = address + "/api/v1/headset/levels/" + id + "?basedOn=" + std::to_string(basedOn),
        .headers = withType(withToken(token), "application/zip"),
        .body = std::move(archive),
    };
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == conflict) {
        return {.result = LevelUploadResult::Conflict};
    }
    if (answer.status == accountIsFull) {
        return {.result = LevelUploadResult::AccountIsFull};
    }
    if (answer.status == noSong || answer.status == tooLarge || answer.status == blocked) {
        return {.result = LevelUploadResult::Refused};
    }
    checkAnswer(answer);
    return readJson(answer, [](const Json& saved) { return LevelUpload{.revision = saved.at("revision").get<int>()}; });
}

bool AccountSite::removeMergedLevel(const std::string& token, const std::string& id, int revision, const std::string& into,
                                    const CancellationToken& cancellation) {
    const HttpRequest request =
        jsonRequest(address + "/api/v1/headset/levels/" + id + "/merged", {{"revision", revision}, {"into", into}}, withToken(token));
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == conflict) {
        return false;
    }
    checkAnswer(answer);
    return true;
}

RankingState AccountSite::ranking(const std::string& token, const CancellationToken& cancellation) {
    const HttpRequest request{.url = address + "/api/v1/headset/ranking", .headers = withToken(token), .body = ""};
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        return {};
    }
    checkAnswer(answer);
    return readJson(answer, [](const Json& state) {
        return RankingState{.hasAgreed = state.at("agreed").get<bool>(), .isExcluded = state.at("excluded").get<bool>()};
    });
}

std::vector<std::string> AccountSite::playTickets(const std::string& token, const CancellationToken& cancellation) {
    const HttpRequest request = jsonRequest(address + "/api/v1/headset/plays/tickets", Json::object(), withToken(token));
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    checkAnswer(answer);
    return readJson(answer, [](const Json& list) { return list.at("tickets").get<std::vector<std::string>>(); });
}

PlayUploadResult AccountSite::sendPlay(const std::string& token, std::string play, const CancellationToken& cancellation) {
    const HttpRequest request{
        .url = address + "/api/v1/headset/plays",
        .headers = withType(withToken(token), "application/octet-stream"),
        .body = std::move(play),
    };
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == tooEarly) {
        return PlayUploadResult::TooEarly;
    }
    if (answer.status == expired) {
        return PlayUploadResult::BadTicket;
    }
    constexpr std::array refusals{notFound, conflict, tooLarge, noSong};
    if (std::ranges::find(refusals, answer.status) != refusals.end()) {
        return PlayUploadResult::Refused;
    }
    checkAnswer(answer);
    return PlayUploadResult::Saved;
}

}
