#pragma once

#include "autochart/community_levels.hpp"

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

enum class ChallengePhase { Mapping, Voting, Results };

struct ChallengeEntry {
    CommunityLevel level;
    bool isWinner = false;
    // Only known with the results.
    std::optional<int> votes;
};

// The week's song that players map, and their levels.
struct Challenge {
    std::string title;
    ChallengePhase phase = ChallengePhase::Mapping;
    std::string songName;
    std::string songAuthorName;
    // Has to be shown; empty for songs without a public licence.
    std::string songLicence;
    std::chrono::sys_seconds mappingEndsAt;
    std::chrono::sys_seconds votingEndsAt;
    // In the order to show them.
    std::vector<ChallengeEntry> entries;
};

// What a linked headset may know about its own part in the voting. Level ids; empty for none.
struct ChallengeBallot {
    std::string vote;
    std::string ownLevelId;
};

// The site's API for the weekly challenge. Throws UserError for every failure, and GenerationCancelled.
class ChallengeSite {
public:
    explicit ChallengeSite(HttpClient& client, std::string address = communityAddress) : client(client), address(std::move(address)) {}

    // Empty without a challenge, also if the site does not know of challenges.
    std::optional<Challenge> current(const CancellationToken& cancellation);
    ChallengeBallot ballot(const std::string& token, const CancellationToken& cancellation);
    // Returns the level that has the vote now. A refusal is thrown with the site's words.
    std::string vote(const std::string& token, const std::string& levelId, const CancellationToken& cancellation);

private:
    HttpClient& client;
    std::string address;
};

// Empty unless the text is an ISO 8601 date and time with a time zone.
std::optional<std::chrono::sys_seconds> parseSiteTime(const std::string& text);
// Such as "2 days 5 hours left".
std::string timeLeftText(std::chrono::seconds left);
// The phase and, until the results, the time left in it.
std::string phaseText(const Challenge& challenge, std::chrono::sys_seconds now);
std::string songText(const Challenge& challenge);
// Who won, or else how many entries there are.
std::string entriesText(const Challenge& challenge);
// What the player can do now. Voting needs a linked headset.
std::string challengeHint(const Challenge& challenge, bool isLinked);
// Its votes and whether it won; empty while that is not known.
std::string entryText(const ChallengeEntry& entry);

}
