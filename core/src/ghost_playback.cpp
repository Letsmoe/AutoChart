#include "autochart/ghost_playback.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>

namespace autochart {
namespace {

constexpr double longestGap = 0.5;

constexpr int beforePoints = 70;
constexpr int afterPoints = 30;
constexpr int centerPoints = 15;
constexpr int linkPoints = 20;
// Metres from the middle of a note at which a cut earns nothing for being exact.
constexpr float widestCut = 0.3f;
constexpr int highestMultiplier = 8;
// The game counts a cut once the swing behind the note is over.
constexpr double secondsToRate = 0.35;
// The recording's own total is the exact one; the game rounds and caps some notes differently.
constexpr double mostCorrection = 0.1;

constexpr std::size_t fewestCuts = 5;
constexpr float mostShift = 0.6f;

PlayPose between(const PlayPose& before, const PlayPose& after, float share) {
    PlayPose pose;
    for (std::size_t axis = 0; axis < 3; axis++) {
        pose.position[axis] = std::lerp(before.position[axis], after.position[axis], share);
    }
    float dot = 0;
    for (std::size_t part = 0; part < 4; part++) {
        dot += before.rotation[part] * after.rotation[part];
    }
    // Both signs stand for the same rotation; the nearer one turns the short way.
    const float way = std::copysign(1.0f, dot);
    float length = 0;
    for (std::size_t part = 0; part < 4; part++) {
        pose.rotation[part] = std::lerp(before.rotation[part], way * after.rotation[part], share);
        length += pose.rotation[part] * pose.rotation[part];
    }
    for (float& part : pose.rotation) {
        part /= std::sqrt(length);
    }
    return pose;
}

PlayPose mirrored(const PlayPose& pose) {
    const auto& [x, y, z, w] = pose.rotation;
    return {.position = {-pose.position[0], pose.position[1], pose.position[2]}, .rotation = {x, -y, -z, w}};
}

class Multiplier {
public:
    int hit() {
        if (value == highestMultiplier) {
            return value;
        }
        progress++;
        if (progress >= value * 2) {
            value *= 2;
            progress = 0;
        }
        return value;
    }

    void mistake() {
        progress = 0;
        value = std::max(1, value / 2);
    }

private:
    int value = 1;
    int progress = 0;
};

int cutPoints(const PlayEvent& event) {
    if (event.isLink) {
        return linkPoints;
    }
    const float exactness = 1 - std::min(1.0f, event.cutDistance / widestCut);
    return static_cast<int>(std::lround(beforePoints * event.beforeRating) + std::lround(centerPoints * exactness) +
                            std::lround(afterPoints * event.afterRating));
}

double countedSeconds(const PlayEvent& event) {
    if (event.kind == PlayEventKind::WallStart) {
        return event.seconds;
    }
    return event.noteSeconds;
}

double shownSeconds(const PlayEvent& event) {
    if (event.isLink) {
        return event.seconds;
    }
    return event.seconds + secondsToRate;
}

struct Points {
    double seconds = 0;
    int points = 0;
};

// The game counts notes in the order they were due, whenever they were cut.
std::vector<Points> pointsOf(const std::vector<PlayEvent>& events, double fromSeconds) {
    std::vector<PlayEvent> counted;
    std::ranges::copy_if(events, std::back_inserter(counted), [&](const PlayEvent& event) { return countedSeconds(event) >= fromSeconds; });
    std::ranges::stable_sort(counted, {}, countedSeconds);
    Multiplier multiplier;
    std::vector<Points> points;
    for (const PlayEvent& event : counted) {
        if (event.kind != PlayEventKind::Cut) {
            multiplier.mistake();
            continue;
        }
        points.push_back({.seconds = shownSeconds(event), .points = cutPoints(event) * multiplier.hit()});
    }
    return points;
}

double correctionOf(const PlayRecording& recording) {
    double total = 0;
    for (const Points& entry : pointsOf(recording.events, -INFINITY)) {
        total += entry.points;
    }
    if (total <= 0) {
        return 1;
    }
    return std::clamp(recording.score / total, 1 - mostCorrection, 1 + mostCorrection);
}

bool tellsHeight(const PlayEvent& event) {
    return event.kind == PlayEventKind::Cut && !event.isLink && event.row >= 0 && event.row < 3;
}

}

std::optional<GhostSabers> ghostSabersAt(const std::vector<PlayFrame>& frames, double seconds) {
    const auto after = std::ranges::upper_bound(frames, seconds, {}, &PlayFrame::seconds);
    if (after == frames.begin()) {
        return std::nullopt;
    }
    const PlayFrame& before = *std::prev(after);
    if (after == frames.end()) {
        if (seconds > before.seconds) {
            return std::nullopt;
        }
        return GhostSabers{.left = before.leftSaber, .right = before.rightSaber};
    }
    const double gap = after->seconds - before.seconds;
    if (gap > longestGap) {
        return std::nullopt;
    }
    const auto share = static_cast<float>((seconds - before.seconds) / gap);
    return GhostSabers{.left = between(before.leftSaber, after->leftSaber, share),
                       .right = between(before.rightSaber, after->rightSaber, share)};
}

void mirrorSabers(std::vector<PlayFrame>& frames) {
    for (PlayFrame& frame : frames) {
        const PlayPose left = mirrored(frame.rightSaber);
        frame.rightSaber = mirrored(frame.leftSaber);
        frame.leftSaber = left;
    }
}

float heightShift(const std::vector<PlayEvent>& events, const std::array<float, 3>& rowHeights) {
    std::vector<float> shifts;
    for (const PlayEvent& event : events) {
        if (tellsHeight(event)) {
            shifts.push_back(rowHeights.at(event.row) - event.cutPoint[1]);
        }
    }
    if (shifts.size() < fewestCuts) {
        return 0;
    }
    const auto middle = shifts.begin() + static_cast<std::ptrdiff_t>(shifts.size() / 2);
    std::ranges::nth_element(shifts, middle);
    return std::clamp(*middle, -mostShift, mostShift);
}

ScoreTimeline::ScoreTimeline(const PlayRecording& recording, double fromSeconds) {
    std::vector<Points> points = pointsOf(recording.events, fromSeconds);
    std::ranges::stable_sort(points, {}, &Points::seconds);
    const double correction = correctionOf(recording);
    double total = 0;
    steps.reserve(points.size());
    for (const Points& entry : points) {
        total += entry.points;
        steps.push_back({.seconds = entry.seconds, .score = static_cast<int>(std::lround(total * correction))});
    }
}

int ScoreTimeline::scoreAt(double seconds) const {
    const auto after = std::ranges::upper_bound(steps, seconds, {}, &Step::seconds);
    if (after == steps.begin()) {
        return 0;
    }
    return std::prev(after)->score;
}

std::size_t writeDifference(int difference, std::span<char16_t> text) {
    std::array<char, 16> digits{};
    char* start = digits.data();
    if (difference > 0) {
        *start++ = '+';
    }
    const char* end = std::to_chars(start, digits.data() + digits.size(), difference).ptr;
    const std::size_t length = std::min(text.size(), static_cast<std::size_t>(end - digits.data()));
    std::copy_n(digits.data(), length, text.begin());
    return length;
}

}
