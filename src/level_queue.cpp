#include "level_queue.hpp"

#include "autochart/level_charts.hpp"
#include "community_library.hpp"
#include "level_player.hpp"
#include "main.hpp"

#include "GlobalNamespace/OVRPlugin.hpp"
#include "UnityEngine/Time.hpp"

#include <algorithm>

namespace autochart {
namespace {

// A break that was interrupted for this long is not counted on.
constexpr std::chrono::seconds longestFrameGap{3};
constexpr float longestFrameSeconds = 0.1f;
// For the game to load a level that is on the headset.
constexpr double mostLoadingSeconds = 60;

CommunityLibrary& library() {
    return CommunityLibrary::instance();
}

// False while the headset is off or the system's menu is open.
bool isHeadsetWorn() {
    return GlobalNamespace::OVRPlugin::get_userPresent() && GlobalNamespace::OVRPlugin::get_hasInputFocus();
}

bool isMissingDownload(const RunEntry& entry) {
    return entry.download && !library().isInstalled(*entry.download);
}

}

LevelQueue& LevelQueue::instance() {
    static LevelQueue queue;
    return queue;
}

void LevelQueue::start(const std::string& title, std::vector<RunEntry> entries) {
    runTitle = title;
    levelRun.start(std::move(entries));
    lastTicked = {RunState::Idle, 0};
    wasWorn = false;
    requestedAttempt = -1;
    retriedAttempt = -1;
    ownDownloads.clear();
    downloadMissing();
    notifyIfChanged();
}

std::string LevelQueue::waitingText() const {
    const RunEntry* entry = levelRun.entry();
    if (entry && isMissingDownload(*entry)) {
        const long percent = static_cast<long>(library().downloadProgress(*entry->download) * 100);
        return "Downloading, " + std::to_string(percent) + "%";
    }
    return "Loading";
}

void LevelQueue::tick() {
    if (!levelRun.isActive()) {
        return;
    }
    watchPresence();
    levelRun.tick(std::min(UnityEngine::Time::get_deltaTime(), longestFrameSeconds));
    if (levelRun.state() == RunState::Preparing) {
        continuePreparing();
    }
    lastTicked = standing();
    lastTickAt = Clock::now();
    notifyIfChanged();
}

void LevelQueue::skip() {
    levelRun.skip();
    notifyIfChanged();
}

void LevelQueue::pause() {
    levelRun.pause();
    notifyIfChanged();
}

void LevelQueue::resume() {
    levelRun.resume();
    notifyIfChanged();
}

void LevelQueue::goOn() {
    levelRun.levelLost();
    levelRun.resume();
    notifyIfChanged();
}

void LevelQueue::stop() {
    cancelDownloads();
    levelRun.stop();
    notifyIfChanged();
}

void LevelQueue::close() {
    levelRun.close();
    notifyIfChanged();
}

LevelQueue::Standing LevelQueue::standing() const {
    return {levelRun.state(), levelRun.position()};
}

// Taking the headset off pauses the break, also if the game slept through it.
void LevelQueue::watchPresence() {
    const bool isWorn = isHeadsetWorn();
    const bool wasTakenOff = wasWorn && !isWorn;
    const bool hasSlept = lastTicked == standing() && Clock::now() - lastTickAt > longestFrameGap;
    wasWorn = isWorn;
    if (wasTakenOff || hasSlept) {
        levelRun.pause();
    }
}

void LevelQueue::continuePreparing() {
    const RunEntry& entry = *levelRun.entry();
    if (requestedAttempt == levelRun.attempt()) {
        if (levelRun.preparingSeconds() - requestedAfterSeconds > mostLoadingSeconds) {
            levelRun.levelUnavailable("the game did not load it");
        }
        return;
    }
    if (waitsForDownload(entry)) {
        return;
    }
    if (!canStartChart(entry.folder, entry.difficulty)) {
        levelRun.levelUnavailable("its files are missing");
        return;
    }
    startEntry(entry);
}

// A download that failed earlier is tried once more when its level is next.
bool LevelQueue::waitsForDownload(const RunEntry& entry) {
    if (!isMissingDownload(entry)) {
        return false;
    }
    if (library().isDownloading(*entry.download)) {
        return true;
    }
    const std::string failure = library().downloadFailure(*entry.download);
    if (!failure.empty() && retriedAttempt == levelRun.attempt()) {
        levelRun.levelUnavailable(failure);
        return true;
    }
    retriedAttempt = levelRun.attempt();
    download(*entry.download);
    return true;
}

void LevelQueue::download(const CommunityLevel& level) {
    if (!library().isDownloading(level)) {
        ownDownloads.push_back(level);
    }
    library().download(level);
}

void LevelQueue::startEntry(const RunEntry& entry) {
    const int attempt = levelRun.attempt();
    // Set first: the level may start or fail within the call.
    requestedAttempt = attempt;
    requestedAfterSeconds = levelRun.preparingSeconds();
    logger.info("Next level: {}", entry.folder.string());
    if (!startLevelFor(entry.folder, entry.difficulty, listenerFor(attempt))) {
        requestedAttempt = -1;
    }
}

// Calls for an attempt that was given up meanwhile are ignored.
LevelListener LevelQueue::listenerFor(int attempt) {
    return {
        .isStillWanted = [this, attempt] { return levelRun.attempt() == attempt && levelRun.state() == RunState::Preparing; },
        .onStarted =
            [this] {
                levelRun.levelStarted();
                notifyIfChanged();
            },
        .onEnded = [this, attempt](const PlayedLevel& played, const std::string&) { levelEnded(attempt, played); },
        .onNotStarted = [this, attempt](const std::string& reason) { levelNotStarted(attempt, reason); },
    };
}

void LevelQueue::levelEnded(int attempt, const PlayedLevel& played) {
    if (levelRun.attempt() != attempt) {
        return;
    }
    levelRun.levelEnded(played);
    notifyIfChanged();
}

void LevelQueue::levelNotStarted(int attempt, const std::string& reason) {
    if (levelRun.attempt() != attempt) {
        return;
    }
    // Without a reason the player has left the menu.
    if (reason.empty()) {
        levelRun.pause();
    } else {
        levelRun.levelUnavailable(reason);
    }
    notifyIfChanged();
}

void LevelQueue::downloadMissing() {
    for (const RunEntry& entry : levelRun.entries()) {
        if (isMissingDownload(entry)) {
            download(*entry.download);
        }
    }
}

// Only those that the run asked for first.
void LevelQueue::cancelDownloads() {
    for (const CommunityLevel& level : ownDownloads) {
        if (library().isDownloading(level)) {
            library().cancelDownload(level);
        }
    }
    ownDownloads.clear();
}

void LevelQueue::notifyIfChanged() {
    if (standing() == notified) {
        return;
    }
    notified = standing();
    if (onChanged) {
        onChanged();
    }
}

}
