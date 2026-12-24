#pragma once

#include "autochart/errors.hpp"
#include "autochart/http_client.hpp"

#include <chrono>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace autochart {

struct OnlineSong {
    std::string videoId;
    std::string title;
    // All artists, separated by commas.
    std::string artist;
    // Who published it, for videos; empty for songs.
    std::string uploader;
    // 0 if unknown.
    int durationSeconds = 0;
    // Small and square, for lists.
    std::string coverUrl;
};

// An app of YouTube's, as which a request is sent.
struct YouTubeApp;

// YouTube does not answer now, or not this visitor. Asking again as another one can work.
class YouTubeRefusal : public UserError {
public:
    using UserError::UserError;
};

// Finds songs on YouTube Music without an account. Not thread-safe.
class YouTubeMusic {
public:
    // The client must outlive this object.
    explicit YouTubeMusic(HttpClient& client, std::chrono::milliseconds retryDelay = std::chrono::seconds(1));

    // Finds songs, and videos for what was never released as a song. Those holding most of the query's words come
    // first, songs before videos. What is too long to be charted is left out.
    std::vector<OnlineSong> search(const std::string& query, const CancellationToken& cancellation);

    // Where the song's best AAC audio can be downloaded during the next hours. Throws YouTubeRefusal if this
    // visitor does not get it.
    std::string audioUrl(const std::string& videoId, const CancellationToken& cancellation);

    // Continues as a new anonymous visitor, after a pause that grows once there were many refusals in a row.
    void changeVisitor(int refusals, const CancellationToken& cancellation);

private:
    std::vector<OnlineSong> searchKind(const std::string& query, const std::string& filter, const CancellationToken& cancellation);
    std::string ask(const YouTubeApp& app, const std::string& endpoint, const std::string& fields, const CancellationToken& cancellation);
    std::string askOnce(const YouTubeApp& app, const std::string& endpoint, const std::string& fields,
                        const CancellationToken& cancellation, int& status);
    void requestVisitorId(const CancellationToken& cancellation);

    HttpClient& client;
    std::chrono::milliseconds retryDelay;
    // Names an anonymous visitor. Without it YouTube gives out no audio.
    std::string visitorId;
};

// Where a song is stored below the folder: "Artist - Title.m4a", for videos "Artist - Title (Uploader).m4a".
std::filesystem::path onlineSongPath(const std::filesystem::path& folder, const OnlineSong& song);

using DownloadProgress = std::function<void(double fraction)>;

// Throws YouTubeRefusal if another address may work, and UserError otherwise. The file appears once it is complete.
void downloadFile(HttpClient& client, const std::string& url, const std::filesystem::path& destination,
                  const CancellationToken& cancellation, const DownloadProgress& reportProgress);

// Downloads a song's sound without its cover. Asks again as long as YouTube refuses it.
void downloadAudio(HttpClient& client, YouTubeMusic& youTube, const std::string& videoId, const std::filesystem::path& destination,
                   const CancellationToken& cancellation, const DownloadProgress& reportProgress);

// Stores a song and, beside it, its cover. The sound is moved from earlierDownload if that file exists.
void downloadSong(HttpClient& client, YouTubeMusic& youTube, const OnlineSong& song, const std::filesystem::path& earlierDownload,
                  const std::filesystem::path& destination, const CancellationToken& cancellation, const DownloadProgress& reportProgress);

}
