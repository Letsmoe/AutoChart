#include "account_jobs.hpp"

#include "autochart/account_site.hpp"
#include "autochart/level_sync.hpp"
#include "autochart/play_sync.hpp"
#include "autochart/song_sync.hpp"
#include "site_requests_of_jobs.hpp"
#include "windows_http_client.hpp"

#include <chrono>
#include <thread>

namespace autochart::pc {
namespace {

void waitFor(std::chrono::duration<double> duration, const CancellationToken& cancellation) {
    constexpr std::chrono::milliseconds step{100};
    const auto end = std::chrono::steady_clock::now() + duration;
    while (std::chrono::steady_clock::now() < end) {
        cancellation.throwIfCancelled();
        std::this_thread::sleep_for(step);
    }
}

SyncPlaces placesIn(const Json& request) {
    const std::filesystem::path data = pathIn(request, "dataFolder");
    std::vector<std::filesystem::path> songFolders;
    for (const Json& folder : request.at("songFolders")) {
        songFolders.push_back(utf8Path(folder.get<std::string>()));
    }
    return {
        .songs = {.downloads = songFolders.at(0), .songs = songFolders, .journal = data / "synced.txt"},
        .levels = {.levels = pathIn(request, "levelsFolder"),
                   .journals = data,
                   .temporary = data / "synced-level",
                   .importJournal = pathIn(request, "importJournal")},
    };
}

}

JobAnswer startLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    const HeadsetLink link = AccountSite(client, siteAddress(request)).startLink(cancellation);
    return {.content = {{"code", link.code}, {"secret", link.secret}, {"secondsBetweenQuestions", link.secondsBetweenQuestions}},
            .samples = {}};
}

// The site tells when the code has expired.
JobAnswer waitForLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    AccountSite site(client, siteAddress(request));
    const HeadsetLink link{.code = "", .secret = request.at("secret").get<std::string>()};
    const std::chrono::duration<double> pause(request.at("secondsBetweenQuestions").get<double>());
    while (true) {
        waitFor(pause, cancellation);
        if (const std::optional<LinkedAccount> account = site.claimLink(link, cancellation)) {
            return {.content = {{"token", account->token}, {"name", account->name}}, .samples = {}};
        }
    }
}

JobAnswer endLink(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    AccountSite(client, siteAddress(request)).unlink(tokenIn(request), cancellation);
    return {};
}

// What was finished before a failure counts, so that is an answer as well.
JobAnswer syncSongsAndLevels(const Json& request, const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    WindowsHttpClient client;
    AccountSite site(client, siteAddress(request));
    const SyncSettings settings{.isDownloading = request.at("isDownloading").get<bool>(),
                                .isUploading = request.at("isUploading").get<bool>()};
    SyncResult result;
    std::string failure;
    bool isUnlinked = false;
    try {
        syncAccount(site, tokenIn(request), settings, placesIn(request), result, cancellation,
                    [&](const std::string& step) { reportProgress(step, 0); });
    } catch (const AccountUnlinked&) {
        isUnlinked = true;
    } catch (const UserError& problem) {
        failure = problem.what();
    }
    std::string text = failure;
    if (failure.empty()) {
        text = syncText(result, settings);
    }
    return {.content = {{"isUnlinked", isUnlinked},
                        {"text", text},
                        {"songsDownloaded", result.downloaded},
                        {"levelsDownloaded", result.levelsDownloaded}},
            .samples = {}};
}

JobAnswer sendPlays(const Json& request, const CancellationToken& cancellation, const ProgressCallback&) {
    WindowsHttpClient client;
    AccountSite site(client, siteAddress(request));
    try {
        const PlaySyncResult result = syncPlays(site, tokenIn(request), WaitingPlays(pathIn(request, "playFolder")), cancellation);
        return {.content = {{"isUnlinked", false},
                            {"takesPart", result.ranking.takesPart()},
                            {"isExcluded", result.ranking.isExcluded},
                            {"sent", result.sent},
                            {"refused", result.refused},
                            {"waiting", result.waiting}},
                .samples = {}};
    } catch (const AccountUnlinked&) {
        return {.content = {{"isUnlinked", true}}, .samples = {}};
    }
}

}
