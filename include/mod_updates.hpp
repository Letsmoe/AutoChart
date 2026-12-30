#pragma once

#include "android_http_client.hpp"
#include "autochart/community_levels.hpp"
#include "autochart/mod_update.hpp"
#include "job_runner.hpp"

#include <functional>
#include <optional>
#include <string>

namespace autochart {

enum class UpdateState { Nothing, Available, NeedsOtherMods, Installing, Failed, Ready };

// Looks for a newer version of the mod once per start of the game, and installs it when the player wants it. The new
// files are used from the next start on. Main thread only.
class ModUpdates {
public:
    static ModUpdates& instance();

    UpdateState state() const {
        return currentState;
    }
    // Only valid when there is something.
    const ModUpdate& update() const {
        return *found;
    }
    // Why the last installation failed.
    const std::string& failure() const {
        return failureText;
    }
    // Of the installation, 0 to 1.
    double fraction();

    void install();
    void resume();
    void pause();

    std::function<void()> onChanged;

private:
    ModUpdates() = default;

    void look();
    void finishLook(const std::optional<ModUpdate>& newer, JobOutcome outcome);
    void finishInstall(JobOutcome outcome, const std::string& text);
    void change(UpdateState state);

    AndroidHttpClient client;
    UpdateSite site{client, communityAddress};
    JobRunner looker;
    JobRunner installer;

    std::optional<ModUpdate> found;
    UpdateState currentState = UpdateState::Nothing;
    std::string failureText;
    bool wasAnswered = false;
};

}
