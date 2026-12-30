#include "mod_updates.hpp"

#include "autochart/errors.hpp"
#include "importer.hpp"
#include "main.hpp"
#include "paths.hpp"

#include <memory>
#include <span>
#include <vector>

namespace autochart {
namespace {

InstalledMod installedMod() {
    return {.platform = "quest", .version = VERSION, .gameVersions = {MOD_GAME_VERSION}, .requirements = MOD_REQUIREMENTS};
}

// The mod itself is installed by then, so a failure only leaves the old version's number in the mod manager.
void refreshManagersCopy(std::span<const std::byte> package, const ModUpdate& update) {
    try {
        refreshPackageCopy(package, update, paths::packageDirectory / MOD_GAME_VERSION, paths::updateDirectory);
    } catch (const UserError& failure) {
        logger.warn("The mod manager's copy was not updated: {}", failure.what());
    }
}

}

ModUpdates& ModUpdates::instance() {
    static ModUpdates updates;
    return updates;
}

double ModUpdates::fraction() {
    return installer.status().fraction;
}

void ModUpdates::look() {
    if (wasAnswered) {
        return;
    }
    const auto newer = std::make_shared<std::optional<ModUpdate>>();
    looker.start(
        [this, newer](const CancellationToken& cancellation, const ProgressCallback&) {
            *newer = site.newerThan(installedMod(), cancellation);
            return std::string();
        },
        [this, newer](JobOutcome outcome, const std::string&) { finishLook(*newer, outcome); });
}

void ModUpdates::finishLook(const std::optional<ModUpdate>& newer, JobOutcome outcome) {
    if (outcome != JobOutcome::Succeeded) {
        return;
    }
    wasAnswered = true;
    if (!newer) {
        return;
    }
    found = newer;
    if (newer->needsOtherMods) {
        change(UpdateState::NeedsOtherMods);
        return;
    }
    change(UpdateState::Available);
}

void ModUpdates::install() {
    const bool canStart = currentState == UpdateState::Available || currentState == UpdateState::Failed;
    if (!canStart) {
        return;
    }
    const bool isStarted = installer.start(
        [this, update = *found](const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
            const std::vector<std::byte> package =
                site.download(update, cancellation, [&](double fraction) { reportProgress("Downloading", fraction); });
            cancellation.throwIfCancelled();
            replaceFiles(package, questDestinations(package, paths::modDataDirectory), paths::updateDirectory);
            refreshManagersCopy(package, update);
            return std::string();
        },
        [this](JobOutcome outcome, const std::string& text) { finishInstall(outcome, text); });
    if (isStarted) {
        change(UpdateState::Installing);
    }
}

void ModUpdates::finishInstall(JobOutcome outcome, const std::string& text) {
    if (outcome == JobOutcome::Cancelled) {
        change(UpdateState::Available);
        return;
    }
    if (outcome == JobOutcome::Failed) {
        failureText = text;
        change(UpdateState::Failed);
        return;
    }
    logger.info("Version {} is installed for the next start", found->version);
    change(UpdateState::Ready);
    // See resumeBackgroundWork.
    Importer::instance().pause();
}

void ModUpdates::resume() {
    look();
}

void ModUpdates::pause() {
    looker.cancel();
    installer.cancel();
}

void ModUpdates::change(UpdateState state) {
    currentState = state;
    if (onChanged) {
        onChanged();
    }
}

}
