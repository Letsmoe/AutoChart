#include "autochart/online_songs.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/song_library.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <regex>
#include <thread>

namespace autochart {

struct YouTubeApp {
    std::string name;
    std::string number;
    std::string version;
    std::string userAgent;
    std::string host;
    // More fields that identify it, as a JSON object.
    std::string device;
};

namespace {

using Json = nlohmann::json;
using Pointer = Json::json_pointer;

// YouTube decides per app what it answers. Versions follow yt-dlp's INNERTUBE_CLIENTS; look there when one
// stops working.
const YouTubeApp musicWebsite{
    .name = "WEB_REMIX",
    .number = "67",
    .version = "1.20260930.01.00",
    .userAgent = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36",
    .host = "https://music.youtube.com",
    .device = "{}",
};
// Gets plain audio addresses, which need no deciphering.
const YouTubeApp visionOs{
    .name = "VISIONOS",
    .number = "101",
    .version = "1.02",
    .userAgent = "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 Safari/605.1.15",
    .host = "https://www.youtube.com",
    .device = R"({"deviceMake":"Apple","deviceModel":"RealityDevice17,1","osName":"visionOS","osVersion":"26.5.23O471"})",
};

// Restrict a search to one kind of result.
constexpr const char* songsFilter = "EgWKAQIIAWoMEA4QChADEAQQCRAF";
constexpr const char* videosFilter = "EgWKAQIQAWoMEA4QChADEAQQCRAF";
constexpr const char* segmentSeparator = " \u2022 ";
constexpr int maxSongSeconds = 20 * 60;
constexpr std::size_t maxSongNameBytes = 160;
constexpr int requestAttempts = 3;
// YouTube refuses 50 to 80 % of all pairs of visitor and song. A refused pair stays refused, and having got one
// song does not help a visitor with the next.
constexpr int refusalsWithoutPause = 10;
constexpr int longestPause = 10;
constexpr const char* largeCoverSize = "=w544-h544";

const Json& at(const Json& json, const char* path) {
    static const Json nothing;
    const Pointer pointer(path);
    if (!json.contains(pointer)) {
        return nothing;
    }
    return json.at(pointer);
}

std::string textAt(const Json& json, const char* path) {
    const Json& value = at(json, path);
    if (!value.is_string()) {
        return "";
    }
    return value;
}

Json parsed(const std::string& answer) {
    Json json = Json::parse(answer, nullptr, false);
    if (json.is_discarded()) {
        throw UserError("YouTube Music gave an answer that could not be read.");
    }
    return json;
}

bool isWorthRetrying(int status) {
    return status == 403 || status == 429 || status >= 500;
}

[[noreturn]] void throwRefused(int status) {
    const std::string message = "YouTube refused the request (" + std::to_string(status) + "). Try again later.";
    if (isWorthRetrying(status)) {
        throw YouTubeRefusal(message);
    }
    throw UserError(message);
}

void waitFor(std::chrono::milliseconds duration, const CancellationToken& cancellation) {
    constexpr std::chrono::milliseconds step{50};
    for (auto waited = std::chrono::milliseconds(0); waited < duration; waited += step) {
        cancellation.throwIfCancelled();
        std::this_thread::sleep_for(step);
    }
}

// "3:20" or "1:03:20"; 0 for anything else.
int durationSeconds(const std::string& text) {
    static const std::regex pattern(R"((?:(\d{1,2}):)?(\d{1,2}):(\d{2}))");
    std::smatch parts;
    if (!std::regex_match(text, parts, pattern)) {
        return 0;
    }
    int seconds = 0;
    for (std::size_t index = 1; index < parts.size(); index++) {
        int value = 0;
        const std::string part = parts[index];
        std::from_chars(part.data(), part.data() + part.size(), value);
        seconds = seconds * 60 + value;
    }
    return seconds;
}

std::string joinedText(const Json& runs) {
    std::string text;
    for (const Json& run : runs) {
        text += textAt(run, "/text");
    }
    return text;
}

// Names are links or plain text, with " & " and ", " between them.
std::string artistNames(const Json& runs) {
    std::string names;
    for (const Json& run : runs) {
        const std::string text = textAt(run, "/text");
        if (text == segmentSeparator) {
            break;
        }
        if (text == " & " || text == ", ") {
            names += ", ";
            continue;
        }
        names += text;
    }
    return names;
}

// The details read "artists, separator, album, separator, duration".
OnlineSong readSong(const Json& row) {
    const Json& details = at(row, "/flexColumns/1/musicResponsiveListItemFlexColumnRenderer/text/runs");
    OnlineSong song{
        .videoId = textAt(row, "/playlistItemData/videoId"),
        .title = joinedText(at(row, "/flexColumns/0/musicResponsiveListItemFlexColumnRenderer/text/runs")),
    };
    if (!details.empty()) {
        song.durationSeconds = durationSeconds(textAt(details.back(), "/text"));
    }
    if (details.size() > 1) {
        song.artist = artistNames(details);
    }
    const Json& covers = at(row, "/thumbnail/musicThumbnailRenderer/thumbnail/thumbnails");
    if (!covers.empty()) {
        song.coverUrl = textAt(covers.back(), "/url");
    }
    return song;
}

bool isUsable(const OnlineSong& song) {
    return !song.videoId.empty() && !song.title.empty() && song.durationSeconds <= maxSongSeconds;
}

void readSection(const Json& section, std::vector<OnlineSong>& songs) {
    for (const Json& entry : at(section, "/musicShelfRenderer/contents")) {
        const OnlineSong song = readSong(at(entry, "/musicResponsiveListItemRenderer"));
        if (isUsable(song)) {
            songs.push_back(song);
        }
    }
}

std::vector<OnlineSong> readSongs(const Json& answer) {
    std::vector<OnlineSong> songs;
    for (const Json& section :
         at(answer, "/contents/tabbedSearchResultsRenderer/tabs/0/tabRenderer/content/sectionListRenderer/contents")) {
        readSection(section, songs);
    }
    return songs;
}

// Videos name the artist in their title, if at all.
OnlineSong readAsVideo(OnlineSong video) {
    video.uploader = video.artist;
    const SongTitle name = splitSongName(video.title);
    if (!name.artist.empty()) {
        video.artist = name.artist;
        video.title = name.title;
    }
    return video;
}

int wordsNotFound(const OnlineSong& song, const std::string& query) {
    return missingWords(song.artist + " " + song.title + " " + song.uploader, query);
}

// The headset's importer reads MP4 but not WebM files. Addresses that must be deciphered are missing.
std::string bestAudio(const Json& answer) {
    std::string url;
    int bestBitrate = 0;
    for (const Json& format : at(answer, "/streamingData/adaptiveFormats")) {
        const int bitrate = format.value("bitrate", 0);
        if (textAt(format, "/mimeType").starts_with("audio/mp4") && format.contains("url") && bitrate > bestBitrate) {
            url = format.at("url");
            bestBitrate = bitrate;
        }
    }
    return url;
}

// Google's image server sends any size asked for at the end of the address.
std::string largeCover(const std::string& url) {
    static const std::regex size(R"(=w\d+-h\d+)");
    return std::regex_replace(url, size, largeCoverSize);
}

// Deletes what an interrupted download leaves behind.
struct UnfinishedFile {
    std::filesystem::path path;

    ~UnfinishedFile() {
        std::error_code failure;
        std::filesystem::remove(path, failure);
    }
};

}

YouTubeMusic::YouTubeMusic(HttpClient& client, std::chrono::milliseconds retryDelay) : client(client), retryDelay(retryDelay) {}

std::vector<OnlineSong> YouTubeMusic::search(const std::string& query, const CancellationToken& cancellation) {
    std::vector<OnlineSong> found = searchKind(query, songsFilter, cancellation);
    for (const OnlineSong& video : searchKind(query, videosFilter, cancellation)) {
        // Live streams have no duration.
        if (video.durationSeconds > 0) {
            found.push_back(readAsVideo(video));
        }
    }
    std::ranges::stable_sort(found, {}, [&](const OnlineSong& song) { return wordsNotFound(song, query); });
    return found;
}

std::vector<OnlineSong> YouTubeMusic::searchKind(const std::string& query, const std::string& filter,
                                                 const CancellationToken& cancellation) {
    const Json fields{{"query", query}, {"params", filter}};
    return readSongs(parsed(ask(musicWebsite, "search", fields.dump(-1, ' ', false, Json::error_handler_t::replace), cancellation)));
}

std::string YouTubeMusic::audioUrl(const std::string& videoId, const CancellationToken& cancellation) {
    const std::string fields = Json{{"videoId", videoId}, {"contentCheckOk", true}, {"racyCheckOk", true}}.dump();
    const Json answer = parsed(ask(visionOs, "player", fields, cancellation));
    const std::string status = textAt(answer, "/playabilityStatus/status");
    const std::string reason = textAt(answer, "/playabilityStatus/reason");
    // Songs for adults also ask for a login, and give them to no visitor.
    if (status == "LOGIN_REQUIRED" && reason.find("your age") == std::string::npos) {
        throw YouTubeRefusal("YouTube refused this song. Try again later.");
    }
    if (status != "OK") {
        throw UserError("YouTube does not play this song: " + reason);
    }
    const std::string url = bestAudio(answer);
    if (url.empty()) {
        throw UserError("YouTube has no audio for this song that the headset can read.");
    }
    return url;
}

void YouTubeMusic::changeVisitor(int refusals, const CancellationToken& cancellation) {
    visitorId.clear();
    waitFor(retryDelay * std::clamp(refusals - refusalsWithoutPause, 0, longestPause), cancellation);
}

// Refusals often pass, so they are retried, with a new visitor where the visitor may be the reason.
std::string YouTubeMusic::ask(const YouTubeApp& app, const std::string& endpoint, const std::string& fields,
                              const CancellationToken& cancellation) {
    if (visitorId.empty()) {
        requestVisitorId(cancellation);
    }
    int status = 0;
    for (int attempt = 0; attempt < requestAttempts; attempt++) {
        const std::string answer = askOnce(app, endpoint, fields, cancellation, status);
        if (status == 200) {
            return answer;
        }
        if (!isWorthRetrying(status) || attempt + 1 == requestAttempts) {
            break;
        }
        waitFor(retryDelay * (1 + 2 * attempt), cancellation);
        if (status == 403) {
            requestVisitorId(cancellation);
        }
    }
    throwRefused(status);
}

std::string YouTubeMusic::askOnce(const YouTubeApp& app, const std::string& endpoint, const std::string& fields,
                                  const CancellationToken& cancellation, int& status) {
    Json clientFields = Json::parse(app.device);
    clientFields.update(
        {{"clientName", app.name}, {"clientVersion", app.version}, {"userAgent", app.userAgent}, {"hl", "en"}, {"gl", "US"}});
    HttpRequest request{
        .url = app.host + "/youtubei/v1/" + endpoint + "?prettyPrint=false",
        .headers = {{"Content-Type", "application/json"},
                    {"Origin", app.host},
                    {"User-Agent", app.userAgent},
                    {"X-YouTube-Client-Name", app.number},
                    {"X-YouTube-Client-Version", app.version}},
        .body = "",
    };
    if (!visitorId.empty()) {
        clientFields["visitorData"] = visitorId;
        request.headers.emplace_back("X-Goog-Visitor-Id", visitorId);
    }
    Json body = Json::parse(fields);
    body["context"]["client"] = clientFields;
    request.body = body.dump(-1, ' ', false, Json::error_handler_t::replace);

    std::string answer;
    status = client.send(
        request,
        [&](std::span<const std::byte> part, std::int64_t) { answer.append(reinterpret_cast<const char*>(part.data()), part.size()); },
        cancellation);
    return answer;
}

void YouTubeMusic::requestVisitorId(const CancellationToken& cancellation) {
    visitorId.clear();
    int status = 0;
    const std::string answer = askOnce(musicWebsite, "visitor_id", "{}", cancellation, status);
    if (status != 200) {
        throwRefused(status);
    }
    visitorId = textAt(parsed(answer), "/responseContext/visitorData");
}

std::filesystem::path onlineSongPath(const std::filesystem::path& folder, const OnlineSong& song) {
    std::string name = song.title;
    if (!song.artist.empty()) {
        name = song.artist + " - " + song.title;
    }
    // Many people upload the same song.
    if (!song.uploader.empty() && song.uploader != song.artist) {
        name += " (" + song.uploader + ")";
    }
    // Files with a leading dot are hidden from the song list.
    name.erase(0, name.find_first_not_of(". "));
    return folder / (sanitizedFileName(name, maxSongNameBytes) + ".m4a");
}

void downloadFile(HttpClient& client, const std::string& url, const std::filesystem::path& destination,
                  const CancellationToken& cancellation, const DownloadProgress& reportProgress) {
    const UnfinishedFile unfinished{destination.string() + ".part"};
    std::ofstream file(unfinished.path, std::ios::binary);
    std::int64_t received = 0;
    std::int64_t expected = 0;
    const auto receive = [&](std::span<const std::byte> part, std::int64_t totalBytes) {
        file.write(reinterpret_cast<const char*>(part.data()), static_cast<std::streamsize>(part.size()));
        received += static_cast<std::int64_t>(part.size());
        expected = totalBytes;
        if (totalBytes > 0) {
            reportProgress(static_cast<double>(received) / static_cast<double>(totalBytes));
        }
    };
    // Without a range the server sends no faster than the song plays.
    const int status = client.send({.url = url, .headers = {{"Range", "bytes=0-"}}, .body = ""}, receive, cancellation);
    file.close();
    if (status >= 300) {
        throwRefused(status);
    }
    if (!file || received == 0 || (expected > 0 && received != expected)) {
        throw UserError("The download is incomplete. Try again.");
    }
    std::filesystem::rename(unfinished.path, destination);
}

// Some visitors get addresses that are refused, and get only such ones for the song.
void downloadAudio(HttpClient& client, YouTubeMusic& youTube, const std::string& videoId, const std::filesystem::path& destination,
                   const CancellationToken& cancellation, const DownloadProgress& reportProgress) {
    for (int refusals = 1;; refusals++) {
        try {
            downloadFile(client, youTube.audioUrl(videoId, cancellation), destination, cancellation, reportProgress);
            return;
        } catch (const YouTubeRefusal&) {
            youTube.changeVisitor(refusals, cancellation);
        }
    }
}

// Without a cover the level gets the mod's own.
void downloadCover(HttpClient& client, const OnlineSong& song, const std::filesystem::path& songPath,
                   const CancellationToken& cancellation) {
    if (song.coverUrl.empty()) {
        return;
    }
    std::filesystem::path cover = songPath;
    cover.replace_extension(".jpg");
    try {
        downloadFile(client, largeCover(song.coverUrl), cover, cancellation, [](double) {});
    } catch (const UserError&) {
        return;
    }
}

void downloadSong(HttpClient& client, YouTubeMusic& youTube, const OnlineSong& song, const std::filesystem::path& earlierDownload,
                  const std::filesystem::path& destination, const CancellationToken& cancellation, const DownloadProgress& reportProgress) {
    std::filesystem::create_directories(destination.parent_path());
    downloadCover(client, song, destination, cancellation);
    std::error_code missing;
    std::filesystem::rename(earlierDownload, destination, missing);
    if (missing) {
        downloadAudio(client, youTube, song.videoId, destination, cancellation, reportProgress);
    }
}

}
