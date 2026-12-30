#pragma once

#include "autochart/chart.hpp"
#include "job_runner.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace autochart {

struct InstalledLevel {
    std::filesystem::path folder;
    std::string title;
    std::string artist;
};

// The levels on the headset that others made, whose songs can get more difficulties. Main thread only.
class InstalledLevels {
public:
    static InstalledLevels& instance();

    // Asks the game for its levels and prepares the covers that are missing, a few at a time in the background.
    void refresh();
    // While a level is played.
    void pause();

    // By title.
    const std::vector<InstalledLevel>& levels() const {
        return known;
    }
    // The mod's own cover until the level's is prepared, or if it has none.
    std::filesystem::path cover(const InstalledLevel& level) const;
    // Empty if the level cannot be read.
    const std::vector<Difficulty>& difficulties(const InstalledLevel& level);

    // Copies the level's song to the mod's songs. Does nothing while another one is copied.
    void takeSong(const InstalledLevel& level);
    bool isTaking();

    // Called when more covers are there.
    std::function<void()> onChanged;
    // Called with the copy.
    std::function<void(const std::filesystem::path&)> onTaken;
    // Called with what went wrong.
    std::function<void(const std::string&)> onFailed;

private:
    using Folders = std::vector<std::filesystem::path>;

    InstalledLevels() = default;

    void prepareNextCovers();
    void finishCovers(const Folders& batch, const Folders& found, JobOutcome outcome);
    void finishTaking(JobOutcome outcome, const std::string& text);

    std::vector<InstalledLevel> known;
    std::map<std::filesystem::path, std::vector<Difficulty>> readDifficulties;

    JobRunner coverLoader;
    Folders waitingCovers;
    std::set<std::filesystem::path> withCover;
    std::set<std::filesystem::path> withoutCover;

    JobRunner taker;
};

}
