#include "playlist_downloads.hpp"

#include "autochart/errors.hpp"
#include "level_content.hpp"
#include "site_requests_of_jobs.hpp"

#include <algorithm>

namespace autochart::pc {
namespace {

Playlist playlistIn(const Json& content) {
    Playlist playlist{.id = content.at("id").get<std::string>()};
    for (const Json& level : content.at("levels")) {
        playlist.levels.push_back(levelIn(level));
    }
    return playlist;
}

std::vector<Playlist> playlistsIn(const Json& contents) {
    std::vector<Playlist> playlists;
    std::ranges::transform(contents, std::back_inserter(playlists), playlistIn);
    return playlists;
}

}

PlaylistDownloads::PlaylistDownloads(const Json& request)
    : levelsFolder(pathIn(request, "levelsFolder")), versions(pathIn(request, "versions")) {}

Json PlaylistDownloads::apply(const Json& command) {
    const std::string name = command.at("command").get<std::string>();
    const bool isAutomatic = command.value("isAutomatic", false);
    std::optional<CommunityLevel> next;
    if (name == "set") {
        playlists = playlistsIn(command.at("playlists"));
    } else if (name == "request") {
        queue.request(missingLevelsOf(command.at("playlist").get<std::string>()));
    } else if (name == "stop") {
        queue.stop(missingLevelsOf(command.at("playlist").get<std::string>()));
    } else if (name == "next") {
        next = queue.next(playlists, isAutomatic, presence());
    } else if (name != "show") {
        throw UserError("The downloads do not know the command " + name + ".");
    }
    Json answer{{"waiting", waiting(isAutomatic)}};
    if (next) {
        answer["next"] = contentOf(*next);
    }
    return answer;
}

bool PlaylistDownloads::isInstalled(const CommunityLevel& level) const {
    std::error_code failure;
    return std::filesystem::exists(levelsFolder / utf8Path(communityFolderName(level)), failure);
}

LevelPresence PlaylistDownloads::presence() const {
    return {
        .isInstalled = [this](const CommunityLevel& level) { return isInstalled(level); },
        .wasInstalled = [this](const CommunityLevel& level) { return !versions.hashOf(communityFolderName(level)).empty(); },
    };
}

std::vector<CommunityLevel> PlaylistDownloads::missingLevelsOf(const std::string& playlistId) const {
    const auto found = std::ranges::find(playlists, playlistId, &Playlist::id);
    if (found == playlists.end()) {
        return {};
    }
    return missingLevels(*found, presence().isInstalled);
}

Json PlaylistDownloads::waiting(bool isAutomatic) const {
    Json names = Json::array();
    const LevelPresence levelPresence = presence();
    for (const Playlist& playlist : playlists) {
        for (const CommunityLevel& level : playlist.levels) {
            if (queue.isWaiting(level, isAutomatic, levelPresence)) {
                names.push_back(communityFolderName(level));
            }
        }
    }
    return names;
}

}
