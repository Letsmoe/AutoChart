#pragma once

#include "autochart/account_site.hpp"
#include "autochart/cancellation.hpp"

#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace autochart {

struct SyncSettings {
    // The account's songs and levels come to the headset.
    bool isDownloading = true;
    // The headset's songs and levels are saved to the account.
    bool isUploading = false;

    bool operator==(const SyncSettings&) const = default;
};

struct SyncFolders {
    // Where downloaded songs go.
    std::filesystem::path downloads;
    // All folders with songs.
    std::vector<std::filesystem::path> songs;
    std::filesystem::path journal;
};

struct SyncResult {
    int downloaded = 0;
    int uploaded = 0;
    int levelsDownloaded = 0;
    int levelsUploaded = 0;
    // Levels that could not be transferred this time.
    int levelsFailed = 0;
    bool isAccountFull = false;
};

// Tells what is being done.
using SyncProgress = std::function<void(const std::string& step)>;

// Brings the songs of the headset and of the account together. A journal remembers every song that went one way or
// the other, so a song that was deleted on one side is neither fetched nor sent again.
class SongSync {
public:
    SongSync(AccountSite& site, SyncFolders folders) : site(site), folders(std::move(folders)) {}

    // Throws UserError, AccountUnlinked and GenerationCancelled. The result then tells what was finished before.
    void run(const std::string& token, const SyncSettings& settings, SyncResult& result, const CancellationToken& cancellation,
             const SyncProgress& reportStep);

private:
    void readJournal();
    void record(const std::string& entry);
    bool isKnown(const std::string& entry) const {
        return journal.contains(entry);
    }

    bool isOnHeadset(const AccountSong& song) const;
    void saveSong(const AccountSong& song, const std::vector<std::byte>& content) const;
    void downloadSongs(const std::string& token, const std::vector<AccountSong>& songs, SyncResult& result,
                       const CancellationToken& cancellation, const SyncProgress& reportStep);
    void uploadSongs(const std::string& token, SyncResult& result, const CancellationToken& cancellation, const SyncProgress& reportStep);
    // Returns false when the account takes no more songs.
    bool uploadSong(const std::string& token, const std::filesystem::path& file, SyncResult& result, const CancellationToken& cancellation,
                    const SyncProgress& reportStep);

    AccountSite& site;
    SyncFolders folders;
    std::set<std::string> journal;
};

// What the player reads after a sync.
std::string syncText(const SyncResult& result, const SyncSettings& settings);

}
