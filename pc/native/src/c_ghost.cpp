#include "autochart_ghost.h"

#include "autochart/ghost_playback.hpp"
#include "c_helpers.hpp"
#include "c_job.hpp"

#include <algorithm>
#include <memory>

using autochart::pc::guarded;

struct AutoChartReplay {
    std::shared_ptr<const autochart::PlayRecording> recording;
};

struct AutoChartGhost {
    std::shared_ptr<const autochart::PlayRecording> recording;
    std::vector<autochart::PlayFrame> frames;
    autochart::ScoreTimeline scores;
};

namespace {

AutoChartPlayPose contentOf(const autochart::PlayPose& pose) {
    AutoChartPlayPose content{};
    std::ranges::copy(pose.position, content.position);
    std::ranges::copy(pose.rotation, content.rotation);
    return content;
}

AutoChartGhost* openGhost(const AutoChartReplay& replay, bool isLeftHanded, double startSeconds) {
    std::vector<autochart::PlayFrame> frames = replay.recording->frames;
    if (replay.recording->isLeftHanded != isLeftHanded) {
        mirrorSabers(frames);
    }
    return new AutoChartGhost{
        .recording = replay.recording, .frames = std::move(frames), .scores = autochart::ScoreTimeline(*replay.recording, startSeconds)};
}

}

AutoChartReplay* autochart_replay_take(AutoChartJob* job) {
    if (job == nullptr) {
        return nullptr;
    }
    return guarded<AutoChartReplay*>(nullptr, nullptr, [&]() -> AutoChartReplay* {
        auto recording = job->job->recording();
        if (recording == nullptr) {
            return nullptr;
        }
        return new AutoChartReplay{std::move(recording)};
    });
}

void autochart_replay_release(AutoChartReplay* replay) {
    delete replay;
}

AutoChartGhost* autochart_ghost_open(AutoChartReplay* replay, int32_t isLeftHanded, double startSeconds) {
    if (replay == nullptr) {
        return nullptr;
    }
    return guarded<AutoChartGhost*>(nullptr, nullptr, [&] { return openGhost(*replay, isLeftHanded != 0, startSeconds); });
}

void autochart_ghost_at(AutoChartGhost* ghost, double seconds, AutoChartGhostMoment* moment) {
    if (ghost == nullptr || moment == nullptr) {
        return;
    }
    const std::optional<autochart::GhostSabers> sabers = autochart::ghostSabersAt(ghost->frames, seconds);
    *moment = {.isShown = sabers.has_value(), .score = ghost->scores.scoreAt(seconds)};
    if (sabers) {
        moment->leftSaber = contentOf(sabers->left);
        moment->rightSaber = contentOf(sabers->right);
    }
}

float autochart_ghost_height(AutoChartGhost* ghost, const float* rowHeights) {
    if (ghost == nullptr || rowHeights == nullptr) {
        return 0;
    }
    return guarded<float>(nullptr, 0,
                          [&] { return autochart::heightShift(ghost->recording->events, {rowHeights[0], rowHeights[1], rowHeights[2]}); });
}

void autochart_ghost_close(AutoChartGhost* ghost) {
    delete ghost;
}

int32_t autochart_difference_text(int32_t difference, uint16_t* text, int32_t capacity) {
    if (text == nullptr || capacity <= 0) {
        return 0;
    }
    return static_cast<int32_t>(
        autochart::writeDifference(difference, {reinterpret_cast<char16_t*>(text), static_cast<std::size_t>(capacity)}));
}
