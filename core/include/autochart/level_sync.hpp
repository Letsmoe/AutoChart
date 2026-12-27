#pragma once

#include "autochart/account_levels.hpp"
#include "autochart/account_site.hpp"
#include "autochart/cancellation.hpp"
#include "autochart/level_merge.hpp"
#include "autochart/song_sync.hpp"

#include <filesystem>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace autochart {

struct LevelFolders {
    // Where the game finds levels.
    std::filesystem::path levels;
    // Holds one journal for each account.
    std::filesystem::path journals;
    // For a level on its way in, or put together on its way out.
    std::filesystem::path temporary;
    // Names the levels the mod generated.
    std::filesystem::path importJournal;
};

// Brings the generated levels of the headset and the unfinished levels of the account together. A level that was
// deleted on one side is neither brought back nor deleted on the other, and if both sides changed, both are kept.
class LevelSync {
public:
    LevelSync(AccountSite& site, LevelFolders folders) : site(site), folders(std::move(folders)) {}

    // Throws UserError, AccountUnlinked and GenerationCancelled. A single level that fails is counted in the
    // result and tried again next time.
    void run(const std::string& token, const SyncSettings& settings, SyncResult& result, const CancellationToken& cancellation,
             const SyncProgress& reportStep);

private:
    struct Run {
        const std::string& token;
        const LevelList& account;
        SyncResult& result;
        const CancellationToken& cancellation;
        const SyncProgress& reportStep;
    };

    void save() const {
        writeLevelJournal(journal, levels);
    }

    struct MergeCandidate {
        // Among the entries.
        std::size_t index = 0;
        bool isGenerated = false;
        bool isNew = false;
        MergeableLevel level;
    };

    bool isComplete(const LevelPart& part) const;
    bool isChanged(const LevelPart& part) const;
    // With the hashes of what the folders hold now.
    std::vector<LevelPart> currentParts(const SyncedLevel& level) const;

    // Entries are named by their place, as the journal grows during a run.
    void trackGeneratedLevels();
    void uploadLevels(const Run& run);
    // Whether the account took no more levels and none has made room since.
    bool isAccountStillFull(const LevelList& account);
    // Returns false when the account takes no more levels.
    bool uploadLevel(const Run& run, std::size_t index);
    bool sendLevel(const Run& run, std::size_t index, const std::vector<LevelPart>& current);
    LevelUpload transfer(const Run& run, const SyncedLevel& level);
    void confirm(const Run& run, SyncedLevel& level, const std::vector<LevelPart>& sent, int revision);
    // Each part that was changed on the headset becomes a level of its own, and the account's is fetched anew.
    void keepBoth(std::size_t index);

    // Generated levels become a part of the account's level of the same song. Two with the same difficulty stay apart.
    void mergeSameSongs(const Run& run);
    bool isReadyToMerge(const Run& run, const SyncedLevel& level) const;
    std::optional<MergeableLevel> describe(const SyncedLevel& level) const;
    // The ones to merge into come first.
    std::vector<MergeCandidate> mergeCandidates(const Run& run) const;
    // Merges what fits into the first one, and takes all of these out of the candidates.
    void mergeFirst(const Run& run, std::vector<MergeCandidate>& candidates);
    // Moves those that can become a part of the target out of the candidates and names their entries.
    static std::vector<std::size_t> takeSources(MergeCandidate& target, std::vector<MergeCandidate>& candidates);
    void mergeInto(const Run& run, std::size_t target, const std::vector<std::size_t>& sources);
    void forgetInterruptedMerges();
    // Takes the levels that became a part of another one out of the account.
    void removeMergedLevels(const Run& run);
    void removeMergedLevel(const Run& run, SyncedLevel& level);

    void downloadLevels(const Run& run);
    void downloadLevel(const Run& run, const ListedLevel& listed);
    std::size_t entryOf(const std::string& id);
    bool install(const Run& run, const ListedLevel& listed, const std::filesystem::path& destination);
    // Takes the installed folder as the account's level and removes those it replaces.
    void adopt(std::size_t index, const ListedLevel& listed, const std::string& folderName);

    AccountSite& site;
    LevelFolders folders;
    std::filesystem::path journal;
    std::vector<SyncedLevel> levels;
    // By this run.
    int createdLevels = 0;
    // Of a merge that broke off in this run. They wait for the next one, as the site may have them already.
    std::set<std::string> unansweredFolders;
};

struct SyncPlaces {
    SyncFolders songs;
    LevelFolders levels;
};

// Levels first: a song must not arrive before the level that was made for it.
void syncAccount(AccountSite& site, const std::string& token, const SyncSettings& settings, const SyncPlaces& places, SyncResult& result,
                 const CancellationToken& cancellation, const SyncProgress& reportStep);

}
