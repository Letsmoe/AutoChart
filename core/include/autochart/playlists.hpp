#pragma once

#include "autochart/community_levels.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace autochart {

// A list of levels that somebody put together on the site and sent to the headset.
struct Playlist {
    std::string id;
    std::string title;
    // May be empty.
    std::string description;
    std::string owner;
    // In the order of the playlist.
    std::vector<CommunityLevel> levels;
};

using LevelCheck = std::function<bool(const CommunityLevel&)>;

struct LevelPresence {
    LevelCheck isInstalled;
    // Also true for levels that the player deleted since.
    LevelCheck wasInstalled;
};

std::vector<CommunityLevel> missingLevels(const Playlist& playlist, const LevelCheck& isInstalled);

// Which levels of the playlists are downloaded next. Missing levels come by themselves once, unless they were on the
// headset before; a request brings them again.
class PlaylistQueue {
public:
    void request(const std::vector<CommunityLevel>& levels);
    void stop(const std::vector<CommunityLevel>& levels);
    bool isWaiting(const CommunityLevel& level, bool isAutomatic, const LevelPresence& presence) const;
    // The first waiting one; it does not wait any more afterwards.
    std::optional<CommunityLevel> next(const std::vector<Playlist>& playlists, bool isAutomatic, const LevelPresence& presence);

private:
    // By level folder name.
    std::set<std::string> requested;
    std::set<std::string> skipped;
};

// Such as "12 levels".
std::string levelCountText(std::size_t count);
// Such as "3 of 12 downloaded".
std::string downloadedText(std::size_t downloaded, std::size_t total);

}
