#include "autochart/playability.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace autochart {
namespace {

// Times are whole frames, whose differences are not exact in floating point.
constexpr double roundingSeconds = 0.001;
// A note this soon after one of the other hand in the same cell cannot be seen in time. Human charts have about 5
// of them in 1000 notes.
constexpr double hiddenSeconds = 0.2;

// Degrees, counterclockwise from rightwards, for Up to DownRight.
constexpr std::array<int, 8> directionAngles{90, 270, 180, 0, 135, 45, 225, 315};

int angleBetween(int firstDirection, int secondDirection) {
    const int difference = std::abs(directionAngles[firstDirection] - directionAngles[secondDirection]);
    if (difference > 180) {
        return 360 - difference;
    }
    return difference;
}

// Both hands in one cell, or the left one right of the right one.
bool clashes(Hand hand, const Note& note, const Note& other) {
    if (note.column == other.column && note.row == other.row) {
        return true;
    }
    if (hand == Hand::Left) {
        return note.column > other.column;
    }
    return note.column < other.column;
}

Hand otherHand(Hand hand) {
    if (hand == Hand::Left) {
        return Hand::Right;
    }
    return Hand::Left;
}

double cellDistance(const Note& first, const Note& second) {
    return std::hypot(first.column - second.column, first.row - second.row);
}

int homeColumn(Hand hand) {
    if (hand == Hand::Left) {
        return 1;
    }
    return 2;
}

}

int oppositeDirection(int direction) {
    constexpr std::array<int, directionCount> opposites{Down, Up, Right, Left, DownRight, DownLeft, UpRight, UpLeft, Any};
    return opposites[direction];
}

PlayabilityMask::PlayabilityMask(const PlayabilityLimits& limits) : limits(limits) {}

bool PlayabilityMask::isReady(Hand hand, double timeSeconds) const {
    const std::vector<double>& recent = recentCutSeconds[static_cast<std::size_t>(hand)];
    if (recent.empty()) {
        return true;
    }
    const auto withinASecond =
        std::count_if(recent.begin(), recent.end(), [&](double cutSeconds) { return timeSeconds - cutSeconds < 1 - roundingSeconds; });
    return timeSeconds - recent.back() > limits.minSecondsBetweenCuts - roundingSeconds && withinASecond < limits.maxCutsPerSecond;
}

bool PlayabilityMask::allows(Hand hand, const Note& note, double timeSeconds, const std::optional<Note>& otherHandNote) const {
    if (!isReady(hand, timeSeconds)) {
        return false;
    }
    const std::optional<LastCut>& last = lastCutOf(hand);
    if (last && (forcesReset(*last, note, timeSeconds) || movesTooFast(*last, note, timeSeconds))) {
        return false;
    }
    return !isHidden(hand, note, timeSeconds) && (!otherHandNote || !clashes(hand, note, *otherHandNote));
}

Note PlayabilityMask::fallbackNote(Hand hand, double timeSeconds, const std::optional<Note>& otherHandNote) const {
    const Note home{.column = homeColumn(hand), .row = 0, .direction = Any};
    Note position = home;
    if (lastCutOf(hand)) {
        position = lastCutOf(hand)->note;
    }

    Note nearest = home;
    double nearestDistance = std::numeric_limits<double>::max();
    for (int cell = 0; cell < columnCount * rowCount; cell++) {
        const Note candidate{.column = cell % columnCount, .row = cell / columnCount, .direction = Any};
        const bool usable = !isHidden(hand, candidate, timeSeconds) && (!otherHandNote || !clashes(hand, candidate, *otherHandNote));
        if (usable && cellDistance(position, candidate) < nearestDistance) {
            nearest = candidate;
            nearestDistance = cellDistance(position, candidate);
        }
    }
    return nearest;
}

void PlayabilityMask::record(Hand hand, const Note& note, double timeSeconds) {
    std::optional<LastCut>& last = lastCuts[static_cast<std::size_t>(hand)];
    int direction = note.direction;
    // A dot is cut on the way back.
    if (direction == Any && last) {
        direction = oppositeDirection(last->direction);
    }
    last = LastCut{.note = note, .direction = direction, .timeSeconds = timeSeconds};

    std::vector<double>& recent = recentCutSeconds[static_cast<std::size_t>(hand)];
    std::erase_if(recent, [&](double cutSeconds) { return timeSeconds - cutSeconds > 1; });
    recent.push_back(timeSeconds);
}

const std::optional<PlayabilityMask::LastCut>& PlayabilityMask::lastCutOf(Hand hand) const {
    return lastCuts[static_cast<std::size_t>(hand)];
}

bool PlayabilityMask::forcesReset(const LastCut& last, const Note& note, double timeSeconds) const {
    if (last.direction == Any || note.direction == Any || timeSeconds - last.timeSeconds >= limits.resetFreeSeconds) {
        return false;
    }
    return angleBetween(note.direction, oppositeDirection(last.direction)) > limits.maxTurnDegrees;
}

bool PlayabilityMask::movesTooFast(const LastCut& last, const Note& note, double timeSeconds) const {
    return cellDistance(last.note, note) > limits.maxCellsPerSecond * (timeSeconds - last.timeSeconds);
}

bool PlayabilityMask::isHidden(Hand hand, const Note& note, double timeSeconds) const {
    const std::optional<LastCut>& other = lastCutOf(otherHand(hand));
    return other && timeSeconds - other->timeSeconds < hiddenSeconds - roundingSeconds && cellDistance(other->note, note) == 0;
}

}
