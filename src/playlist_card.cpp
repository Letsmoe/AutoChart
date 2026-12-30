#include "playlist_card.hpp"

#include "community_library.hpp"
#include "importer.hpp"
#include "level_queue.hpp"
#include "menu_widgets.hpp"
#include "paths.hpp"
#include "playlist_library.hpp"

#include "bsml/shared/BSML-Lite.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

namespace autochart {
namespace {

constexpr Box progressBox{37, -30.9f, 56, 1.2f};
constexpr Box leftButtonBox{21.5f, -35.8f, 30, 7};
constexpr Box rightButtonBox{52.5f, -35.8f, 30, 7};
constexpr Box onlyButtonBox{37, -35.8f, 34, 7};
constexpr float playAllFontSize = 4.5f;

struct PlaylistCard {
    UnityW<UnityEngine::GameObject> part;
    UnityW<UnityEngine::GameObject> downloadPart;

    CardHeader header;
    CardList levels;
    UnityW<UnityEngine::UI::Button> downloadButton;
    UnityW<UnityEngine::UI::Button> playAllButton;
    ProgressBar progressBar;
};

PlaylistCard card;
// Of the shown playlist.
std::string shownId;
PlaylistState shownState;

PlaylistLibrary& playlistLibrary() {
    return PlaylistLibrary::instance();
}

std::string statusText() {
    // After a failure the waiting levels pause; the failure says more than a count that stands still.
    const bool isStalled = !shownState.current && !shownState.failure.empty();
    if (shownState.isDownloading && !isStalled) {
        const std::size_t number = std::min(shownState.downloaded + 1, shownState.total);
        return "Downloading, " + std::to_string(number) + " of " + std::to_string(shownState.total);
    }
    if (!shownState.failure.empty()) {
        return shownState.failure;
    }
    return downloadedText(shownState.downloaded, shownState.total);
}

void showProgress() {
    double levelProgress = 0;
    if (shownState.current) {
        levelProgress = CommunityLibrary::instance().downloadProgress(*shownState.current);
    }
    const double done = static_cast<double>(shownState.downloaded) + levelProgress;
    card.progressBar.show(static_cast<float>(done / static_cast<double>(std::max<std::size_t>(1, shownState.total))));
}

void downloadShown() {
    if (const Playlist* playlist = playlistLibrary().find(shownId)) {
        playlistLibrary().download(*playlist);
    }
}

void cancelShown() {
    if (const Playlist* playlist = playlistLibrary().find(shownId)) {
        playlistLibrary().cancelDownload(*playlist);
    }
}

// At the difficulty chosen for generated levels, or the closest one.
RunEntry runEntry(const CommunityLevel& level) {
    const std::size_t difficulty = closestDifficulty(level, Importer::instance().chosenSettings().difficulty);
    return {.title = level.title,
            .note = "",
            .folder = CommunityLibrary::instance().levelFolder(level),
            .difficulty = level.difficulties.at(difficulty).difficulty,
            .download = level};
}

void playShown() {
    const Playlist* playlist = playlistLibrary().find(shownId);
    if (!playlist) {
        return;
    }
    std::vector<RunEntry> entries;
    std::ranges::transform(playlist->levels, std::back_inserter(entries), runEntry);
    LevelQueue::instance().start(playlist->title, std::move(entries));
}

void showButtons() {
    const bool canDownload = !shownState.isDownloading && shownState.downloaded < shownState.total;
    card.downloadPart->SetActive(shownState.isDownloading);
    card.downloadButton->get_gameObject()->SetActive(canDownload);
    card.playAllButton->get_gameObject()->SetActive(shownState.total > 0);
    if (canDownload || shownState.isDownloading) {
        place(card.playAllButton, rightButtonBox);
        return;
    }
    place(card.playAllButton, onlyButtonBox);
}

std::filesystem::path coverOf(const std::vector<CardRow>& rows) {
    if (rows.empty()) {
        return paths::defaultCover;
    }
    return rows.front().cover;
}

std::string creditText(const Playlist& playlist) {
    if (playlist.description.empty()) {
        return "by " + playlist.owner;
    }
    return "by " + playlist.owner + " - " + playlist.description;
}

}

void buildPlaylistCard(UnityEngine::Transform* root, const std::function<void(int)>& onLevelPressed) {
    card.part = addPart(root, "AutoChartPlaylist");
    UnityEngine::Transform* part = card.part->get_transform();
    card.header.build(part);
    card.levels.build(part, onLevelPressed);
    card.downloadButton = addSmallButton(part, "Download", leftButtonBox, downloadShown);
    card.playAllButton = addMainButton(part, "Play all", playShown);
    BSML::Lite::SetButtonTextSize(card.playAllButton, playAllFontSize);
    card.downloadPart = addPart(part, "AutoChartPlaylistDownload");
    card.progressBar = addProgressBar(card.downloadPart->get_transform(), progressBox);
    addSmallButton(card.downloadPart->get_transform(), "Cancel", leftButtonBox, cancelShown);
    card.part->SetActive(false);
}

void showPlaylistCard(const Playlist& playlist, const std::vector<CardRow>& rows) {
    shownId = playlist.id;
    shownState = playlistLibrary().state(playlist);
    card.part->SetActive(true);
    card.header.show(coverOf(rows), playlist.title, creditText(playlist), statusText());
    card.levels.show(playlist.id, rows);
    showButtons();
    if (shownState.isDownloading) {
        showProgress();
    }
}

void hidePlaylistCard() {
    card.part->SetActive(false);
}

void animatePlaylistCard() {
    if (shownState.isDownloading) {
        showProgress();
    }
}

}
