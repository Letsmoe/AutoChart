#include "autochart/community_levels.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_archive.hpp"
#include "autochart/sha256.hpp"
#include "site_requests.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <utility>

namespace autochart {
namespace {

using Json = nlohmann::json;
using Content = std::vector<std::byte>;

constexpr std::size_t maxAnswerBytes = 2'000'000;
constexpr std::size_t maxCoverBytes = 2'000'000;
// The site publishes levels of up to 40 MB.
constexpr std::size_t maxArchiveBytes = 45'000'000;

constexpr int succeeded = 200;
constexpr int notFound = 404;

Content fetch(HttpClient& client, const std::string& url, std::size_t maxBytes, const CancellationToken& cancellation,
              const DownloadProgress& reportProgress) {
    SiteAnswer answer = askSite(client, {.url = url, .headers = {}, .body = ""}, maxBytes, cancellation, reportProgress);
    if (answer.status == notFound) {
        throw UserError("This level is no longer on the site");
    }
    if (answer.status != succeeded) {
        throwRefused(answer.status);
    }
    return std::move(answer.content);
}

// It becomes part of a folder's name.
bool isPlainId(const std::string& id) {
    constexpr std::size_t maxIdBytes = 64;
    return !id.empty() && id.size() <= maxIdBytes &&
           std::ranges::all_of(id, [](unsigned char character) { return std::isalnum(character) || character == '-' || character == '_'; });
}

std::optional<Difficulty> difficultyNamed(const std::string& name) {
    const auto found = std::ranges::find_if(allDifficulties, [&](Difficulty difficulty) { return difficultyName(difficulty) == name; });
    if (found == allDifficulties.end()) {
        return std::nullopt;
    }
    return *found;
}

std::vector<CommunityDifficulty> readDifficulties(const Json& list) {
    std::vector<CommunityDifficulty> difficulties;
    for (const Json& entry : list) {
        const std::optional<Difficulty> difficulty = difficultyNamed(entry.at("name").get<std::string>());
        if (!difficulty || entry.at("characteristic") != "Standard") {
            continue;
        }
        difficulties.push_back({
            .difficulty = *difficulty,
            .noteCount = entry.at("notes").get<int>(),
            .notesPerSecond = entry.at("notesPerSecond").get<double>(),
        });
    }
    std::ranges::sort(difficulties, {}, &CommunityDifficulty::difficulty);
    return difficulties;
}

CommunityLevel readLevel(const Json& entry) {
    return CommunityLevel{
        .id = entry.at("id").get<std::string>(),
        .version = entry.at("version").get<int>(),
        .title = entry.at("title").get<std::string>(),
        .artist = entry.at("songAuthorName").get<std::string>(),
        .mapper = entry.at("mapper").get<std::string>(),
        .songLicence = entry.at("songLicence").get<std::string>(),
        .durationSeconds = entry.at("durationSeconds").get<double>(),
        .difficulties = readDifficulties(entry.at("difficulties")),
        .upvotes = entry.at("upvotes").get<int>(),
        .downvotes = entry.at("downvotes").get<int>(),
        .downloads = entry.at("downloads").get<int>(),
        .coverUrl = entry.at("coverUrl").get<std::string>(),
        .archiveUrl = entry.at("archiveUrl").get<std::string>(),
        .archiveSha256 = entry.at("archiveSha256").get<std::string>(),
    };
}

CommunityPage readPage(const Content& answer, const std::string& filesAddress) {
    const Json page =
        Json::parse(reinterpret_cast<const char*>(answer.data()), reinterpret_cast<const char*>(answer.data() + answer.size()));
    CommunityPage result{.levels = {}, .hasMore = page.at("hasMore").get<bool>()};
    for (const Json& entry : page.at("levels")) {
        CommunityLevel level = readLevel(entry);
        if (!level.coverUrl.starts_with(filesAddress)) {
            level.coverUrl.clear();
        }
        if (isPlainId(level.id) && !level.difficulties.empty() && level.archiveUrl.starts_with(filesAddress)) {
            result.levels.push_back(std::move(level));
        }
    }
    return result;
}

BoardPlace readPlace(const Json& entry) {
    return {
        .place = entry.at("place").get<int>(),
        .playerName = entry.at("playerName").get<std::string>(),
        .accuracy = entry.at("accuracy").get<double>(),
        .isBeingChecked = entry.at("isBeingChecked").get<bool>(),
    };
}

LevelBoard readBoard(const Content& answer) {
    const Json board =
        Json::parse(reinterpret_cast<const char*>(answer.data()), reinterpret_cast<const char*>(answer.data() + answer.size()));
    LevelBoard result{.stars = board.at("stars").get<double>(), .places = {}, .own = std::nullopt};
    for (const Json& entry : board.at("places")) {
        result.places.push_back(readPlace(entry));
    }
    if (board.contains("own")) {
        result.own = readPlace(board.at("own"));
    }
    return result;
}

}

CommunityPage CommunitySite::search(const std::string& query, int page, const CancellationToken& cancellation) {
    const std::string url = address + "/api/v1/levels?sort=new&page=" + std::to_string(page) + "&query=" + urlEncoded(query);
    const Content answer = fetch(client, url, maxAnswerBytes, cancellation, ignoreProgress);
    try {
        return readPage(answer, address + "/api/files/");
    } catch (const Json::exception&) {
        throw UserError("The site's answer could not be read");
    }
}

void CommunitySite::downloadCover(const CommunityLevel& level, const std::filesystem::path& destination,
                                  const CancellationToken& cancellation) {
    const Content cover = fetch(client, level.coverUrl, maxCoverBytes, cancellation, ignoreProgress);
    std::ofstream(destination, std::ios::binary)
        .write(reinterpret_cast<const char*>(cover.data()), static_cast<std::streamsize>(cover.size()));
}

void CommunitySite::downloadLevel(const CommunityLevel& level, const std::filesystem::path& folder, const CancellationToken& cancellation,
                                  const DownloadProgress& reportProgress) {
    const Content archive = fetch(client, level.archiveUrl, maxArchiveBytes, cancellation, reportProgress);
    if (sha256(archive) != level.archiveSha256) {
        throw UserError("The download is damaged. Try again");
    }
    cancellation.throwIfCancelled();
    unpackLevel(archive, folder);
}

LevelBoard CommunitySite::board(const CommunityLevel& level, Difficulty difficulty, const std::string& token,
                                const CancellationToken& cancellation) {
    HttpRequest request{.url = address + "/api/v1/levels/" + level.id +
                               "/leaderboard?characteristic=Standard&difficulty=" + std::string(difficultyName(difficulty)),
                        .headers = {},
                        .body = ""};
    if (!token.empty()) {
        request.headers.emplace_back("Authorization", "Bearer " + token);
    }
    const SiteAnswer answer = askSite(client, request, maxAnswerBytes, cancellation);
    if (answer.status == notFound) {
        throw UserError("This level has no leaderboard yet");
    }
    if (answer.status != succeeded) {
        throwRefused(answer.status);
    }
    try {
        return readBoard(answer.content);
    } catch (const Json::exception&) {
        throw UserError("The site's answer could not be read");
    }
}

std::string communityFolderName(const CommunityLevel& level) {
    return "Community " + level.id + " v" + std::to_string(level.version);
}

void InstalledVersions::remember(const CommunityLevel& level) const {
    const std::string folderName = communityFolderName(level);
    if (hashOf(folderName) != level.archiveSha256) {
        std::ofstream(file, std::ios::app) << level.archiveSha256 << ' ' << folderName << '\n';
    }
}

// The last line about a folder counts.
std::string InstalledVersions::hashOf(const std::string& folderName) const {
    std::string found;
    std::ifstream lines(file);
    for (std::string line; std::getline(lines, line);) {
        const std::size_t hashEnd = line.find(' ');
        if (hashEnd != std::string::npos && line.substr(hashEnd + 1) == folderName) {
            found = line.substr(0, hashEnd);
        }
    }
    return found;
}

std::size_t closestDifficulty(const CommunityLevel& level, Difficulty wanted) {
    const auto harder = std::ranges::upper_bound(level.difficulties, wanted, {}, &CommunityDifficulty::difficulty);
    if (harder == level.difficulties.begin()) {
        return 0;
    }
    return static_cast<std::size_t>(harder - level.difficulties.begin()) - 1;
}

std::string mapperText(const CommunityLevel& level) {
    const std::string text = "Mapped by " + level.mapper;
    const int votes = level.upvotes + level.downvotes;
    if (votes == 0) {
        return text;
    }
    return text + ", " + std::to_string(100 * level.upvotes / votes) + "% like it";
}

std::string licenceText(const CommunityLevel& level) {
    if (level.songLicence.empty()) {
        return "";
    }
    return "Song licence: " + level.songLicence;
}

std::string notesText(const CommunityDifficulty& difficulty) {
    std::array<char, 32> perSecond{};
    std::snprintf(perSecond.data(), perSecond.size(), "%.1f", difficulty.notesPerSecond);
    return std::to_string(difficulty.noteCount) + " notes, " + perSecond.data() + " per second";
}

std::string placeText(const BoardPlace& place) {
    return std::to_string(place.place) + ". " + place.playerName;
}

std::string accuracyText(const BoardPlace& place) {
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.2f%%", std::floor(place.accuracy * 10'000) / 100);
    if (place.isBeingChecked) {
        return std::string(text.data()) + ", being checked";
    }
    return text.data();
}

}
