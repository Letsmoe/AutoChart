#include "autochart/playlists.hpp"

#include <algorithm>
#include <iterator>

namespace autochart {

std::vector<CommunityLevel> missingLevels(const Playlist& playlist, const LevelCheck& isInstalled) {
    std::vector<CommunityLevel> missing;
    std::ranges::remove_copy_if(playlist.levels, std::back_inserter(missing), isInstalled);
    return missing;
}

void PlaylistQueue::request(const std::vector<CommunityLevel>& levels) {
    for (const CommunityLevel& level : levels) {
        const std::string folderName = communityFolderName(level);
        skipped.erase(folderName);
        requested.insert(folderName);
    }
}

void PlaylistQueue::stop(const std::vector<CommunityLevel>& levels) {
    for (const CommunityLevel& level : levels) {
        const std::string folderName = communityFolderName(level);
        requested.erase(folderName);
        skipped.insert(folderName);
    }
}

bool PlaylistQueue::isWaiting(const CommunityLevel& level, bool isAutomatic, const LevelPresence& presence) const {
    const std::string folderName = communityFolderName(level);
    if (skipped.contains(folderName) || presence.isInstalled(level)) {
        return false;
    }
    if (requested.contains(folderName)) {
        return true;
    }
    return isAutomatic && !presence.wasInstalled(level);
}

std::optional<CommunityLevel> PlaylistQueue::next(const std::vector<Playlist>& playlists, bool isAutomatic, const LevelPresence& presence) {
    const auto waits = [&](const CommunityLevel& level) { return isWaiting(level, isAutomatic, presence); };
    for (const Playlist& playlist : playlists) {
        const auto found = std::ranges::find_if(playlist.levels, waits);
        if (found != playlist.levels.end()) {
            stop({*found});
            return *found;
        }
    }
    return std::nullopt;
}

std::string levelCountText(std::size_t count) {
    if (count == 0) {
        return "No levels";
    }
    if (count == 1) {
        return "1 level";
    }
    return std::to_string(count) + " levels";
}

std::string downloadedText(std::size_t downloaded, std::size_t total) {
    if (total == 0) {
        return "No levels";
    }
    if (downloaded == total) {
        return "All downloaded";
    }
    return std::to_string(downloaded) + " of " + std::to_string(total) + " downloaded";
}

}
