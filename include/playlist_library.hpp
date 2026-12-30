#pragma once

#include "android_http_client.hpp"
#include "autochart/account_site.hpp"
#include "autochart/playlists.hpp"
#include "job_runner.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

struct PlaylistState {
    std::size_t downloaded = 0;
    std::size_t total = 0;
    // Levels of it are being downloaded or wait for it.
    bool isDownloading = false;
    // One of its levels that the community library has.
    std::optional<CommunityLevel> current;
    // Of a missing level; empty if none failed.
    std::string failure;
};

// The playlists that the account sent to the headset. Downloads their missing levels one after the other with the
// community library, unless downloading from the account is switched off. Main thread only.
class PlaylistLibrary {
public:
    static PlaylistLibrary& instance();

    const std::vector<Playlist>& playlists() const {
        return received;
    }
    // Null if the playlist is not there any more.
    const Playlist* find(const std::string& id) const;
    PlaylistState state(const Playlist& playlist) const;

    void download(const Playlist& playlist);
    void cancelDownload(const Playlist& playlist);

    // Asks the site for the playlists now, if signed in.
    void refresh();
    // For another account.
    void clear();
    void resume();
    void pause();

    // Called when the playlists changed.
    std::function<void()> onChanged;

private:
    // Empty if the site has no playlists to offer.
    using Answer = std::optional<std::vector<Playlist>>;

    PlaylistLibrary();

    LevelPresence presence() const;
    void finishRefresh(const std::string& token, const Answer& answer, bool isUnlinked, JobOutcome outcome, const std::string& text);
    void refreshLater();
    void continueDownloads();
    void notify();

    AndroidHttpClient client;
    AccountSite site{client};
    JobRunner fetcher;

    std::vector<Playlist> received;
    PlaylistQueue queue;
    bool isPaused = true;
    // Whether the next refresh is scheduled.
    bool isRefreshAwaited = false;
};

}
