#pragma once

#include "autochart/playlists.hpp"

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>
#include <vector>

namespace autochart::pc {

// Which levels of the playlists are downloaded next, for levels in one folder.
class PlaylistDownloads {
public:
    explicit PlaylistDownloads(const nlohmann::json& request);

    // Answers with what waits afterwards. Throws UserError for an unknown command.
    nlohmann::json apply(const nlohmann::json& command);

private:
    bool isInstalled(const CommunityLevel& level) const;
    LevelPresence presence() const;
    std::vector<CommunityLevel> missingLevelsOf(const std::string& playlistId) const;
    nlohmann::json waiting(bool isAutomatic) const;

    std::filesystem::path levelsFolder;
    InstalledVersions versions;
    std::vector<Playlist> playlists;
    PlaylistQueue queue;
};

}
