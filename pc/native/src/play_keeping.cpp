#include "play_keeping.hpp"

#include "autochart/errors.hpp"
#include "autochart/play_recording.hpp"
#include "autochart/play_sync.hpp"
#include "level_choices.hpp"
#include "site_requests_of_jobs.hpp"

#include <algorithm>
#include <utility>

namespace autochart::pc {
namespace {

PlayPose poseOf(const AutoChartPlayPose& pose) {
    return {.position = std::to_array(pose.position), .rotation = std::to_array(pose.rotation)};
}

PlayFrame frameOf(const AutoChartPlayFrame& frame) {
    return {
        .seconds = frame.seconds, .head = poseOf(frame.head), .leftSaber = poseOf(frame.leftSaber), .rightSaber = poseOf(frame.rightSaber)};
}

PlayEvent eventOf(const AutoChartPlayEvent& event) {
    if (event.kind < AUTOCHART_PLAY_CUT || event.kind > AUTOCHART_PLAY_WALL) {
        throw UserError("The play holds something unknown.");
    }
    return {.kind = static_cast<PlayEventKind>(event.kind),
            .isLink = event.isLink != 0,
            .color = event.color,
            .column = event.column,
            .row = event.row,
            .noteSeconds = event.noteSeconds,
            .seconds = event.seconds,
            .saberSpeed = event.saberSpeed,
            .cutPoint = std::to_array(event.cutPoint),
            .cutDistance = event.cutDistance,
            .beforeRating = event.beforeRating,
            .afterRating = event.afterRating};
}

PlayRecording recordingOf(const Json& request, std::span<const AutoChartPlayFrame> frames, std::span<const AutoChartPlayEvent> events) {
    PlayRecording recording{.characteristic = "Standard",
                            .difficulty = std::string(difficultyName(levelSettings(request).difficulty)),
                            .score = request.at("score").get<int>(),
                            .isLeftHanded = request.at("isLeftHanded").get<bool>(),
                            .gameVersion = request.at("gameVersion").get<std::string>()};
    std::ranges::transform(frames, std::back_inserter(recording.frames), frameOf);
    std::ranges::transform(events, std::back_inserter(recording.events), eventOf);
    return recording;
}

struct PlayPlaces {
    std::string levelFolderName;
    std::filesystem::path versions;
    std::filesystem::path plays;
};

JobAnswer keep(PlayRecording recording, const PlayPlaces& places) {
    recording.levelHash = InstalledVersions(places.versions).hashOf(places.levelFolderName);
    if (recording.levelHash.empty()) {
        return {.content = {{"isKept", false}}, .samples = {}};
    }
    WaitingPlays(places.plays).add(waitingPlay(recording));
    return {.content = {{"isKept", true}}, .samples = {}};
}

}

std::unique_ptr<Job> keepPlay(const Json& request, std::span<const AutoChartPlayFrame> frames, std::span<const AutoChartPlayEvent> events,
                              const std::string& modVersion) {
    PlayRecording recording = recordingOf(request, frames, events);
    recording.modVersion = modVersion;
    const PlayPlaces places{.levelFolderName = request.at("levelFolderName").get<std::string>(),
                            .versions = pathIn(request, "versions"),
                            .plays = pathIn(request, "playFolder")};
    return std::make_unique<Job>(
        [recording = std::move(recording), places](const CancellationToken&, const ProgressCallback&) { return keep(recording, places); },
        JobPriority::BelowNormal);
}

}
