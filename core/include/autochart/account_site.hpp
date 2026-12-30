#pragma once

#include "autochart/community_levels.hpp"
#include "autochart/errors.hpp"
#include "autochart/http_client.hpp"
#include "autochart/playlists.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace autochart {

// The headset was unlinked on the site.
class AccountUnlinked : public UserError {
public:
    AccountUnlinked() : UserError("This headset is not linked to an account any more") {}
};

// The player enters the code on the page while signed in there.
struct HeadsetLink {
    std::string code;
    // What the headset asks with whether the code was entered. Nobody else may see it.
    std::string secret;
    int secondsToEnter = 0;
    int secondsBetweenQuestions = 0;
};

struct LinkedAccount {
    // Opens the account's songs. Must not be logged.
    std::string token;
    std::string name;
};

struct AccountSong {
    std::string id;
    // Without the extension, which comes with its dot.
    std::string name;
    std::string extension;
    std::uintmax_t bytes = 0;
    std::string sha256;
};

enum class UploadResult {
    Saved,
    // The site will never take this file: it is no song it knows, too large or blocked.
    Refused,
    AccountIsFull,
};

inline constexpr std::uintmax_t maxAccountSongBytes = 30'000'000;
// Of the zip with the song.
inline constexpr std::uintmax_t maxLevelUploadBytes = 40'000'000;

// An unfinished level of the account.
struct ListedLevel {
    // 32 hexadecimal digits.
    std::string id;
    // Goes up with every change.
    int revision = 0;
    std::string songName;
    std::string songAuthorName;
    bool hasSong = false;
};

struct LevelList {
    std::string accountId;
    std::vector<ListedLevel> levels;
};

enum class LevelUploadResult {
    Saved,
    // The account's level is not the one the change was made to.
    Conflict,
    // The site will not take this level as it is.
    Refused,
    AccountIsFull,
};

struct LevelUpload {
    LevelUploadResult result = LevelUploadResult::Saved;
    // Of the saved level.
    int revision = 0;
};

struct RankingState {
    // To sending recordings of the plays and showing the scores.
    bool hasAgreed = false;
    bool isExcluded = false;

    bool takesPart() const {
        return hasAgreed && !isExcluded;
    }
};

enum class PlayUploadResult {
    Saved,
    // The site will never take this play.
    Refused,
    // Less time has passed since the ticket than the level lasts.
    TooEarly,
    BadTicket,
};

// A difficulty of a level on the site that suits the player.
struct SuggestedChart {
    CommunityLevel level;
    Difficulty difficulty = Difficulty::Easy;
    double stars = 0;
};

struct Suggestions {
    // What the player manages well; empty while there are too few plays.
    std::optional<double> stars;
    std::vector<SuggestedChart> charts;
};

// The site's API for a headset that is linked to an account. Throws UserError for every failure, and
// GenerationCancelled.
class AccountSite {
public:
    explicit AccountSite(HttpClient& client, std::string address = communityAddress) : client(client), address(std::move(address)) {}

    HeadsetLink startLink(const CancellationToken& cancellation);
    // Empty until the code was entered. Answers with the account only once.
    std::optional<LinkedAccount> claimLink(const HeadsetLink& link, const CancellationToken& cancellation);

    // Leaves out songs whose files the mod cannot use.
    std::vector<AccountSong> songs(const std::string& token, const CancellationToken& cancellation);
    // Empty if the song is blocked or was removed meanwhile.
    std::optional<std::vector<std::byte>> download(const std::string& token, const AccountSong& song,
                                                   const CancellationToken& cancellation);
    UploadResult upload(const std::string& token, const std::string& fileName, std::string content, const CancellationToken& cancellation);
    void unlink(const std::string& token, const CancellationToken& cancellation);

    // The playlists sent to this headset. Empty if the site has none to offer.
    std::optional<std::vector<Playlist>> playlists(const std::string& token, const CancellationToken& cancellation);

    // Empty if the site has no suggestions or the player did not switch them on there.
    std::optional<Suggestions> suggestions(const std::string& token, const CancellationToken& cancellation);

    // Empty if the site only keeps songs.
    std::optional<LevelList> levels(const std::string& token, const CancellationToken& cancellation);
    // The zip with the song. Empty if the level is blocked or was removed meanwhile.
    std::optional<std::vector<std::byte>> downloadLevel(const std::string& token, const std::string& id,
                                                        const CancellationToken& cancellation);
    // basedOn is the revision that was changed, 0 for a new level.
    LevelUpload saveLevel(const std::string& token, const std::string& id, int basedOn, std::string archive,
                          const CancellationToken& cancellation);
    // Removes a level that is a part of another one by now. False if the account keeps it, as something would be lost.
    bool removeMergedLevel(const std::string& token, const std::string& id, int revision, const std::string& into,
                           const CancellationToken& cancellation);

    RankingState ranking(const std::string& token, const CancellationToken& cancellation);
    // Each lets one play in. The oldest first; the site gives out the same ones until they are used.
    std::vector<std::string> playTickets(const std::string& token, const CancellationToken& cancellation);
    PlayUploadResult sendPlay(const std::string& token, std::string play, const CancellationToken& cancellation);

private:
    HttpClient& client;
    std::string address;
};

}
