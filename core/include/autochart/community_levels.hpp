#pragma once

#include "autochart/chart.hpp"
#include "autochart/http_client.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

inline constexpr const char* communityAddress = "https://autochart.dev";

struct CommunityDifficulty {
    Difficulty difficulty = Difficulty::Easy;
    int noteCount = 0;
    double notesPerSecond = 0;
};

// A level that somebody published on the site.
struct CommunityLevel {
    std::string id;
    int version = 1;
    std::string title;
    std::string artist;
    std::string mapper;
    // Has to be shown; empty for songs without a public licence.
    std::string songLicence;
    double durationSeconds = 0;
    // The ones for two sabers, easiest first.
    std::vector<CommunityDifficulty> difficulties;
    int upvotes = 0;
    int downvotes = 0;
    int downloads = 0;
    // Empty without a cover.
    std::string coverUrl;
    std::string archiveUrl;
    std::string archiveSha256;
};

struct CommunityPage {
    std::vector<CommunityLevel> levels;
    bool hasMore = false;
};

// A place on the leaderboard of a difficulty.
struct BoardPlace {
    int place = 0;
    std::string playerName;
    // 0 to 1.
    double accuracy = 0;
    // Waits for a moderator.
    bool isBeingChecked = false;
};

struct LevelBoard {
    double stars = 0;
    // The best ones.
    std::vector<BoardPlace> places;
    // The player's own, if they are linked and have one.
    std::optional<BoardPlace> own;
};

using DownloadProgress = std::function<void(double fraction)>;

// The site's API for the mod. Throws UserError for every failure, and GenerationCancelled.
class CommunitySite {
public:
    // Files are only taken from the same address.
    explicit CommunitySite(HttpClient& client, std::string address = communityAddress) : client(client), address(std::move(address)) {}

    // The newest first. An empty query finds all levels. Leaves out levels the mod cannot play.
    CommunityPage search(const std::string& query, int page, const CancellationToken& cancellation);
    void downloadCover(const CommunityLevel& level, const std::filesystem::path& destination, const CancellationToken& cancellation);
    // Creates the folder with the level's files.
    void downloadLevel(const CommunityLevel& level, const std::filesystem::path& folder, const CancellationToken& cancellation,
                       const DownloadProgress& reportProgress);
    // The token may be empty; with it the board also holds the own place.
    LevelBoard board(const CommunityLevel& level, Difficulty difficulty, const std::string& token, const CancellationToken& cancellation);

private:
    HttpClient& client;
    std::string address;
};

// The folder name of the level, another one for each version.
std::string communityFolderName(const CommunityLevel& level);

// Which version of a level each folder holds, by the hash of its zip. The site only takes scores with it.
class InstalledVersions {
public:
    explicit InstalledVersions(std::filesystem::path file) : file(std::move(file)) {}

    void remember(const CommunityLevel& level) const;
    // Empty for folders that did not come from the site.
    std::string hashOf(const std::string& folderName) const;

private:
    std::filesystem::path file;
};

// The place among the level's difficulties of the hardest one that is not harder than wanted, else of the easiest.
std::size_t closestDifficulty(const CommunityLevel& level, Difficulty wanted);

// Who made the level and how others like it.
std::string mapperText(const CommunityLevel& level);
// Empty for songs without a public licence.
std::string licenceText(const CommunityLevel& level);
std::string notesText(const CommunityDifficulty& difficulty);
// Such as "12. Mia".
std::string placeText(const BoardPlace& place);
// Such as "94.31%", never rounded up.
std::string accuracyText(const BoardPlace& place);

}
