#pragma once

#include "android_http_client.hpp"
#include "autochart/community_levels.hpp"
#include "job_runner.hpp"

#include <functional>
#include <optional>
#include <string>

namespace autochart {

// Loads the leaderboard of the difficulty the player looks at. Main thread only.
class LevelBoards {
public:
    static LevelBoards& instance();

    // Among friends the board holds only the player and their friends, and needs an account.
    void load(const CommunityLevel& level, Difficulty difficulty, bool isAmongFriends);
    // Empty until it is loaded.
    const std::optional<LevelBoard>& board() const {
        return loaded;
    }
    // Empty unless loading failed.
    const std::string& failure() const {
        return failedLoad;
    }

    void resume();
    void pause();

    // Called when the board or a failure is there.
    std::function<void()> onChanged;

private:
    struct Request {
        CommunityLevel level;
        Difficulty difficulty = Difficulty::Expert;
        bool isAmongFriends = false;
        int number = 0;
    };

    LevelBoards() = default;

    void start();
    void finish(int number, const LevelBoard& board, JobOutcome outcome, const std::string& text);

    AndroidHttpClient client;
    CommunitySite site{client};
    JobRunner runner;

    // Until it is answered or fails.
    std::optional<Request> wanted;
    int requestCount = 0;
    std::optional<LevelBoard> loaded;
    std::string failedLoad;
    bool isPaused = false;
};

}
