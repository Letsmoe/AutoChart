#pragma once

#include "android_http_client.hpp"
#include "autochart/community_levels.hpp"
#include "job_runner.hpp"

#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace autochart {

enum class SearchState { Searching, Failed, HasMore, Complete };

// Searches the levels on the site and installs the ones the player asks for. Asks the site for nothing before
// the first search. Main thread only.
class CommunityLibrary {
public:
    static CommunityLibrary& instance();

    // Replaces the levels, once the query has not changed for a moment: the keyboard reports every letter.
    // Does nothing if the query was answered a short time ago.
    void search(const std::string& query);
    // Also tries again after a failure.
    void loadMore();
    const std::vector<CommunityLevel>& levels() const {
        return found;
    }
    SearchState searchState() const;
    const std::string& searchFailure() const {
        return failedSearch;
    }
    // What is searched for.
    const std::string& searchedWords() const {
        return query;
    }

    void download(const CommunityLevel& level);
    // Whether any level is being downloaded or waits for it.
    bool hasDownloads() const {
        return !downloads.empty();
    }
    void cancelDownload(const CommunityLevel& level);
    // Whether the level is being downloaded or waits for it.
    bool isDownloading(const CommunityLevel& level) const;
    // Of the level that is downloaded, 0 to 1; 0 for the waiting ones.
    double downloadProgress(const CommunityLevel& level);
    // Empty unless the last download failed.
    std::string downloadFailure(const CommunityLevel& level) const;

    bool isInstalled(const CommunityLevel& level) const;
    // For levels that did not come through a search: scores and ghosts need to know the version in the folder.
    void rememberIfInstalled(const CommunityLevel& level) const;
    std::filesystem::path levelFolder(const CommunityLevel& level) const;
    // Of an installed level.
    std::optional<std::filesystem::path> songFile(const CommunityLevel& level) const;
    // The mod's own cover until the level's is there.
    std::filesystem::path cover(const CommunityLevel& level) const;
    // Also loads the covers of these levels, in place of the ones asked for before.
    void showCovers(std::vector<CommunityLevel> levels);
    // Holds the folders of all levels.
    const std::filesystem::path& levelsFolder() const {
        return levelsRoot;
    }

    void resume();
    void pause();

    // Called when the levels, a cover or a download changed.
    std::function<void()> onChanged;
    // Called when a download ended, however it did.
    std::function<void(JobOutcome)> onDownloadEnded;

private:
    using Clock = std::chrono::steady_clock;

    struct Request {
        std::string query;
        int page = 0;

        bool operator==(const Request&) const = default;
    };

    CommunityLibrary();

    bool isAnswerFresh() const;
    void continueSearch();
    void finishSearch(const Request& request, const CommunityPage& page, JobOutcome outcome, const std::string& text);
    void addLevels(const CommunityPage& page);
    void addMissingCovers(const std::vector<CommunityLevel>& levels, std::vector<CommunityLevel>& batch) const;
    void loadCovers();
    void continueDownloads();
    void finishDownload(const CommunityLevel& level, JobOutcome outcome, const std::string& text);
    void dequeue(const CommunityLevel& level);
    void notify();

    AndroidHttpClient client;
    CommunitySite site{client};
    std::filesystem::path levelsRoot;
    JobRunner searcher;
    JobRunner coverLoader;
    JobRunner downloader;

    std::string query;
    // Until it is answered or fails.
    std::optional<Request> wanted;
    std::optional<Clock::time_point> answeredAt;
    int nextPage = 0;
    bool hasMore = false;
    std::string failedSearch;
    std::vector<CommunityLevel> found;

    // Besides the found levels.
    std::vector<CommunityLevel> coveredLevels;
    std::set<std::filesystem::path> triedCovers;
    std::set<std::filesystem::path> loadedCovers;

    // The first one is running unless the library is paused.
    std::vector<CommunityLevel> downloads;
    // By level id.
    std::map<std::string, std::string> failedDownloads;
    bool isPaused = false;
};

}
