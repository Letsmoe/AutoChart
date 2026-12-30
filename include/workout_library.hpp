#pragma once

#include "android_http_client.hpp"
#include "autochart/account_site.hpp"
#include "autochart/level_charts.hpp"
#include "autochart/level_run.hpp"
#include "autochart/workout.hpp"
#include "job_runner.hpp"

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace autochart {

// Looks at the levels on the headset and at the account's suggestions, and plans a workout from them. Main thread
// only.
class WorkoutLibrary {
public:
    static WorkoutLibrary& instance();

    // Looks at the levels again and plans once that is done.
    void look();
    // Gives up looking, for example while a level is played.
    void cancel();
    bool isLooking() const {
        return looking;
    }
    bool wasLooked() const {
        return looked;
    }

    int minutes() const {
        return wish.minutes;
    }
    // Moves the wished time by this much, within the limits.
    void addMinutes(int change);
    Toughness toughness() const {
        return wish.toughness;
    }
    void setToughness(Toughness toughness);
    // The difficulties that the player can name as their level, after "For you" if the site knows it.
    std::vector<std::string_view> levelNames() const;
    int levelChoice() const;
    void setLevelChoice(int choice);
    // Another mix of levels.
    void shuffle();

    const WorkoutPlan& plan() const {
        return planned;
    }
    std::string statusText() const;
    // The planned levels, in order.
    std::vector<RunEntry> entries() const;

    // Called when the plan changed.
    std::function<void()> onChanged;

private:
    // A level that may be part of a workout.
    struct Candidate {
        std::string song;
        std::string title;
        std::filesystem::path folder;
        double seconds = 0;
        std::vector<WorkoutChart> charts;
        // Of a suggested level that is not on the headset.
        std::optional<CommunityLevel> download;
        // By chart.
        std::vector<Difficulty> difficulties;
    };

    struct InstalledFolder {
        std::string song;
        std::string title;
        std::filesystem::path folder;
        double seconds = 0;
        // When files were last added to or removed from it.
        std::filesystem::file_time_type changed;
    };

    // Of a folder as it was at that time.
    using ChartKey = std::pair<std::filesystem::path, std::filesystem::file_time_type>;
    using ChartCache = std::map<ChartKey, std::vector<LevelChart>>;

    struct Found {
        ChartCache charts;
        std::optional<Suggestions> suggestions;
        bool isUnlinked = false;
    };

    WorkoutLibrary() = default;

    static std::vector<InstalledFolder> installedFolders();
    static void setStars(std::vector<WorkoutChart>& charts, const SuggestedChart& suggested);
    void lookAgain();
    void finishLooking(const std::string& token, const std::vector<InstalledFolder>& folders, const Found& found, JobOutcome outcome);
    void addInstalled(const InstalledFolder& installed);
    void addSuggestion(const SuggestedChart& suggested);
    void replan();
    std::optional<Difficulty> chosenLevel() const;

    AndroidHttpClient client;
    AccountSite site{client};
    JobRunner looker;

    ChartCache chartCache;
    std::vector<Candidate> candidates;
    std::optional<double> siteStars;
    // Empty while the site's stars or the difficulty for generated levels stand for the player's level.
    std::optional<Difficulty> namedLevel;
    WorkoutWish wish;
    WorkoutPlan planned;
    bool looking = false;
    bool looked = false;
};

}
