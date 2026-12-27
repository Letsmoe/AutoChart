#pragma once

#include "android_http_client.hpp"
#include "decoration/site_sabers.hpp"
#include "job_runner.hpp"

#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

// Searches the sabers on the site and installs the ones the player asks for. Asks the site for nothing before
// the first search. Main thread only.
class SaberLibrary {
public:
    static SaberLibrary& instance();

    // Replaces the sabers, once the query has not changed for a moment: the keyboard reports every letter.
    void search(const std::string& query);
    // Also tries again after a failure.
    void loadMore();
    const std::vector<SiteSaber>& sabers() const {
        return found;
    }
    bool isSearching() const {
        return wantedPage.has_value();
    }
    bool hasMore() const {
        return isMoreThere;
    }
    // Empty unless the last search failed.
    const std::string& searchFailure() const {
        return failedSearch;
    }

    // Does nothing while another saber is downloaded.
    void download(const SiteSaber& saber);
    void cancelDownload();
    bool isDownloading(const std::string& saberId) const;
    double downloadProgress();
    // Empty unless the last download failed.
    std::string downloadFailure(const std::string& saberId) const;

    // Gets a saber to look at without installing it. Only the last one asked for is loaded.
    void loadView(const SiteSaber& saber);
    bool isLoadingView(const std::string& saberId) const;

    const SaberShelf& shelf() const {
        return installedSabers;
    }
    // Null for the game's own, and for one of the site before its view is loaded.
    std::optional<SaberMesh> mesh(const SaberChoice& choice) const;

    void resume();
    void pause();

    // Called when the sabers or a download changed.
    std::function<void()> onChanged;

private:
    SaberLibrary();

    void continueSearch();
    void finishSearch(const std::string& answeredQuery, const SiteSaberPage& page, JobOutcome outcome, const std::string& text);
    void finishDownload(const std::string& saberId, JobOutcome outcome, const std::string& text);
    void continueView();
    void finishView(const std::string& saberId, JobOutcome outcome);
    void notify();

    AndroidHttpClient client;
    SaberSite site{client};
    SaberShelf installedSabers;
    SaberShelf viewedSabers;
    JobRunner searcher;
    JobRunner downloader;
    JobRunner viewer;

    // None before the first search.
    std::optional<std::string> query;
    // Until it is answered or fails.
    std::optional<int> wantedPage;
    int nextPage = 0;
    bool isMoreThere = false;
    std::string failedSearch;
    std::vector<SiteSaber> found;

    // Until it is loaded or fails.
    std::optional<SiteSaber> wantedView;

    std::optional<std::string> downloadedId;
    // By saber id.
    std::map<std::string, std::string> failedDownloads;
    bool isPaused = false;
};

}
