#include "playlist_library.hpp"

#include "account.hpp"
#include "community_library.hpp"
#include "main.hpp"
#include "paths.hpp"
#include "storage.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"

#include <algorithm>
#include <memory>

namespace autochart {
namespace {

// As often as the account's songs.
constexpr float secondsBetweenRefreshes = 60;

CommunityLibrary& library() {
    return CommunityLibrary::instance();
}

// Whether missing levels are downloaded without the player asking.
bool isAutomatic() {
    return Account::instance().settings().isDownloading && hasFreeStorage(library().levelsFolder());
}

void addToState(PlaylistState& state, const CommunityLevel& level) {
    if (library().isInstalled(level)) {
        state.downloaded++;
        return;
    }
    // The running one is preferred over waiting ones.
    if (library().isDownloading(level)) {
        state.isDownloading = true;
        if (!state.current || library().downloadProgress(level) > 0) {
            state.current = level;
        }
    }
    if (state.failure.empty()) {
        state.failure = library().downloadFailure(level);
    }
}

}

PlaylistLibrary& PlaylistLibrary::instance() {
    static PlaylistLibrary playlistLibrary;
    return playlistLibrary;
}

// A failed download waits for the next refresh, so that a lost connection does not fail every level at once.
PlaylistLibrary::PlaylistLibrary() {
    library().onDownloadEnded = [this](JobOutcome outcome) {
        if (outcome != JobOutcome::Failed) {
            continueDownloads();
        }
    };
}

const Playlist* PlaylistLibrary::find(const std::string& id) const {
    const auto found = std::ranges::find(received, id, &Playlist::id);
    if (found == received.end()) {
        return nullptr;
    }
    return &*found;
}

LevelPresence PlaylistLibrary::presence() const {
    return {
        .isInstalled = [](const CommunityLevel& level) { return library().isInstalled(level); },
        .wasInstalled =
            [](const CommunityLevel& level) {
                return !InstalledVersions(paths::communityVersions).hashOf(communityFolderName(level)).empty();
            },
    };
}

PlaylistState PlaylistLibrary::state(const Playlist& playlist) const {
    PlaylistState state{.total = playlist.levels.size()};
    const LevelPresence levelPresence = presence();
    const bool isDownloadingByItself = isAutomatic();
    for (const CommunityLevel& level : playlist.levels) {
        addToState(state, level);
        state.isDownloading = state.isDownloading || queue.isWaiting(level, isDownloadingByItself, levelPresence);
    }
    return state;
}

void PlaylistLibrary::download(const Playlist& playlist) {
    queue.request(missingLevels(playlist, presence().isInstalled));
    continueDownloads();
    notify();
}

void PlaylistLibrary::cancelDownload(const Playlist& playlist) {
    const std::vector<CommunityLevel> missing = missingLevels(playlist, presence().isInstalled);
    queue.stop(missing);
    for (const CommunityLevel& level : missing) {
        if (library().isDownloading(level)) {
            library().cancelDownload(level);
        }
    }
    continueDownloads();
    notify();
}

// Only one level at a time goes to the library, so that the player's own downloads do not wait for a whole playlist.
void PlaylistLibrary::continueDownloads() {
    if (isPaused || library().hasDownloads() || received.empty()) {
        return;
    }
    if (const std::optional<CommunityLevel> level = queue.next(received, isAutomatic(), presence())) {
        library().download(*level);
    }
}

void PlaylistLibrary::refresh() {
    const std::string token = Account::instance().token();
    if (isPaused || token.empty()) {
        return;
    }
    const auto answer = std::make_shared<Answer>();
    const auto isUnlinked = std::make_shared<bool>(false);
    fetcher.start(
        [this, token, answer, isUnlinked](const CancellationToken& cancellation, const ProgressCallback&) {
            try {
                *answer = site.playlists(token, cancellation);
            } catch (const AccountUnlinked&) {
                *isUnlinked = true;
                throw;
            }
            return std::string();
        },
        [this, token, answer, isUnlinked](JobOutcome outcome, const std::string& text) {
            finishRefresh(token, *answer, *isUnlinked, outcome, text);
        });
}

// Without a connection the playlists stay as they were.
void PlaylistLibrary::finishRefresh(const std::string& token, const Answer& answer, bool isUnlinked, JobOutcome outcome,
                                    const std::string& text) {
    if (isUnlinked) {
        Account::instance().endLink(token);
        return;
    }
    if (token != Account::instance().token() || outcome == JobOutcome::Cancelled) {
        refresh();
        return;
    }
    refreshLater();
    if (outcome == JobOutcome::Failed) {
        logger.info("No playlists: {}", text);
        return;
    }
    received = answer.value_or(std::vector<Playlist>{});
    for (const Playlist& playlist : received) {
        std::ranges::for_each(playlist.levels, [](const CommunityLevel& level) { library().rememberIfInstalled(level); });
    }
    continueDownloads();
    notify();
}

void PlaylistLibrary::refreshLater() {
    if (isRefreshAwaited) {
        return;
    }
    isRefreshAwaited = true;
    BSML::MainThreadScheduler::ScheduleAfterTime(secondsBetweenRefreshes, [this] {
        isRefreshAwaited = false;
        refresh();
    });
}

void PlaylistLibrary::clear() {
    fetcher.cancel();
    received.clear();
    queue = PlaylistQueue();
    notify();
}

void PlaylistLibrary::resume() {
    const bool wasPaused = isPaused;
    isPaused = false;
    if (wasPaused) {
        refresh();
        continueDownloads();
    }
}

void PlaylistLibrary::pause() {
    isPaused = true;
    fetcher.cancel();
}

void PlaylistLibrary::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
