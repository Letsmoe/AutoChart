#pragma once

#include "autochart/chart.hpp"
#include "autochart/errors.hpp"
#include "autochart/http_client.hpp"
#include "autochart/play_recording.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

// The CMake option AUTOCHART_SITE_ADDRESS builds the mod against another site.
// siteFolderPrefix keeps the folders of another site's levels apart from the real ones'.
#ifdef AUTOCHART_SITE_ADDRESS
inline constexpr const char* communityAddress = AUTOCHART_SITE_ADDRESS;
inline constexpr const char* siteFolderPrefix = "Test ";
#else
inline constexpr const char* communityAddress = "https://autochart.dev";
inline constexpr const char* siteFolderPrefix = "";
#endif

// The address as players read it, without the scheme.
std::string siteName();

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
    // Made by AutoChart and hardly edited by hand.
    bool isAiGenerated = false;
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

// A play on a leaderboard that can be raced.
struct RaceOpponent {
    std::string playId;
    std::string playerName;
    // 0 to 1.
    double accuracy = 0;
    // The code of the link that dares to beat this play; empty for plays from the leaderboard.
    std::string linkCode;
    // Only for dares.
    std::optional<int> scoreToBeat;
};

// A link that was sent to the headset on the site.
struct SentDare {
    CommunityLevel level;
    Difficulty difficulty = Difficulty::Expert;
    RaceOpponent opponent;
    // Another one for every time it is sent.
    std::string sentAt;
};

// Whom the player may race on a difficulty.
struct RaceChoices {
    // Both best first; a friend is not among the others.
    std::vector<RaceOpponent> friends;
    std::vector<RaceOpponent> others;
    std::optional<RaceOpponent> own;
};

// The site does not show this play any more.
class ReplayGone : public UserError {
public:
    ReplayGone() : UserError("This replay is not there any more") {}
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
    // The token may be empty; with it the board also holds the own place, and it can be the one among friends.
    LevelBoard board(const CommunityLevel& level, Difficulty difficulty, const std::string& token, const CancellationToken& cancellation,
                     bool isAmongFriends = false);

    // The token may be empty; then there are no friends and no own play.
    RaceChoices raceChoices(const CommunityLevel& level, Difficulty difficulty, const std::string& token,
                            const CancellationToken& cancellation);
    PlayRecording replay(const std::string& playId, const std::string& token, const CancellationToken& cancellation);

    // Empty if nothing was sent, also by a site that knows no links.
    std::optional<SentDare> sentDare(const std::string& token, const CancellationToken& cancellation);
    // Like replay, for the play of a link.
    PlayRecording dareReplay(const std::string& code, const std::string& token, const CancellationToken& cancellation);
    // Makes the link of one of the player's own plays. Resolves to its address as it is typed.
    std::string makeScoreLink(const std::string& playId, const std::string& token, const CancellationToken& cancellation);

private:
    PlayRecording recordingAt(const std::string& path, const std::string& token, const CancellationToken& cancellation);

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
// Whether a score beats the one of a dare.
std::string dareResultText(const std::string& playerName, int scoreToBeat, int score);
// What a finished run says about its dare. Empty without one, for levels that were not cleared and for changed ones,
// which decide nothing.
std::optional<std::string> dareVerdict(const std::optional<RaceOpponent>& dare, bool isRunChanged, bool isCleared, int score);

}
