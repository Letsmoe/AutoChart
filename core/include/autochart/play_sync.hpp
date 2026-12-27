#pragma once

#include "autochart/account_site.hpp"

#include <filesystem>
#include <string>
#include <vector>

namespace autochart {

// The plays that were not sent yet, one file each.
class WaitingPlays {
public:
    explicit WaitingPlays(std::filesystem::path folder) : folder(std::move(folder)) {}

    // The oldest one makes room when there are too many.
    void add(const std::string& play) const;
    // The oldest first.
    std::vector<std::filesystem::path> files() const;
    void clear() const;
    // Takes a play out of the waiting ones. Only the last refused one stays, for finding out why it was.
    void setRefusedAside(const std::filesystem::path& file) const;

private:
    std::filesystem::path folder;
};

struct PlaySyncResult {
    RankingState ranking;
    int sent = 0;
    // The site will never take these.
    int refused = 0;
    // For the next time.
    int waiting = 0;
};

// Asks whether the player takes part in the leaderboards. If so it sends the waiting plays and gets tickets for
// the next ones, else it deletes them. Throws UserError for every failure, and GenerationCancelled.
PlaySyncResult syncPlays(AccountSite& site, const std::string& token, const WaitingPlays& plays, const CancellationToken& cancellation);

}
