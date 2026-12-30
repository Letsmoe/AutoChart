#include "accessibility_notes.hpp"

#include "autochart/playability.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace autochart {
namespace {

// Times are floating point numbers, whose differences are not exact.
constexpr double roundingSeconds = 0.001;
constexpr double beatTolerance = 0.01;
// As in the model's manifest.
constexpr double resetFreeSeconds = 0.75;
constexpr double maxTurnDegrees = 90;
// How far a cut may turn from the way back of the one before.
constexpr int maxTurnFromReturn = 45;

// What one saber can do on its own, a little below each hand's limits of the model's manifest.
PlayabilityLimits oneSaberLimits(Difficulty difficulty) {
    constexpr std::array<double, 5> minSeconds{0.5, 0.36, 0.24, 0.2, 0.16};
    constexpr std::array<int, 5> maxPerSecond{2, 2, 3, 4, 5};
    constexpr std::array<double, 5> maxCellsPerSecond{15, 15, 20, 32, 40};
    const auto index = static_cast<std::size_t>(difficulty);
    return {.resetFreeSeconds = resetFreeSeconds,
            .maxTurnDegrees = maxTurnDegrees,
            .maxCellsPerSecond = maxCellsPerSecond[index],
            .minSecondsBetweenCuts = minSeconds[index],
            .maxCutsPerSecond = maxPerSecond[index]};
}

struct Moment {
    double seconds = 0;
    // The note whose place and cut the one hand takes over.
    std::size_t source = 0;
    double weight = 0;
};

struct SliderEnds {
    std::set<std::size_t> chainHeads;
    std::set<std::size_t> arcHeads;
    std::set<std::size_t> arcTails;
};

void addNote(std::set<std::size_t>& notes, const std::optional<std::size_t>& note) {
    if (note) {
        notes.insert(*note);
    }
}

SliderEnds sliderEnds(const LevelObjects& level) {
    SliderEnds ends;
    for (const PlaySlider& slider : level.sliders) {
        const std::optional<std::size_t> head = noteAt(level, slider.hand, slider.headSeconds, slider.head);
        if (slider.isChain) {
            addNote(ends.chainHeads, head);
            continue;
        }
        addNote(ends.arcHeads, head);
        addNote(ends.arcTails, noteAt(level, slider.hand, slider.tailSeconds, slider.tail));
    }
    return ends;
}

// Whole beats carry the rhythm most, then halves and quarters.
double beatAccent(double beat) {
    constexpr std::array<double, 3> divisions{1, 2, 4};
    constexpr std::array<double, 3> accents{3, 2, 1};
    for (std::size_t index = 0; index < divisions.size(); index++) {
        const double position = beat * divisions[index];
        if (std::abs(position - std::round(position)) < beatTolerance) {
            return accents[index];
        }
    }
    return 0;
}

// How much a note is worth keeping next to the others of its moment.
int sourceRank(const LevelObjects& level, const SliderEnds& ends, Hand hand, std::size_t index) {
    if (ends.chainHeads.contains(index)) {
        return 3;
    }
    if (ends.arcHeads.contains(index) || ends.arcTails.contains(index)) {
        return 2;
    }
    if (level.notes[index].hand == hand) {
        return 1;
    }
    return 0;
}

double momentWeight(const LevelObjects& level, const SliderEnds& ends, const std::vector<std::size_t>& notes, std::size_t source) {
    double weight = beatAccent(level.notes[source].beat);
    const bool isDouble =
        std::ranges::any_of(notes, [&](std::size_t index) { return level.notes[index].hand != level.notes[source].hand; });
    if (isDouble) {
        weight += 1.5;
    }
    if (ends.chainHeads.contains(source) || ends.arcHeads.contains(source)) {
        weight += 1;
    }
    if (ends.arcTails.contains(source)) {
        weight += 0.5;
    }
    return weight;
}

Moment momentOf(const LevelObjects& level, const SliderEnds& ends, Hand hand, const std::vector<std::size_t>& notes) {
    const std::size_t source =
        *std::ranges::max_element(notes, {}, [&](std::size_t index) { return sourceRank(level, ends, hand, index); });
    return {.seconds = level.notes[notes.front()].seconds, .source = source, .weight = momentWeight(level, ends, notes, source)};
}

std::vector<Moment> momentsOf(const LevelObjects& level, Hand hand) {
    const SliderEnds ends = sliderEnds(level);
    std::vector<Moment> moments;
    std::vector<std::size_t> together;
    for (const std::size_t index : notesInTimeOrder(level)) {
        if (!together.empty() && level.notes[index].seconds - level.notes[together.front()].seconds >= sameMomentSeconds) {
            moments.push_back(momentOf(level, ends, hand, together));
            together.clear();
        }
        together.push_back(index);
    }
    if (!together.empty()) {
        moments.push_back(momentOf(level, ends, hand, together));
    }
    return moments;
}

bool isTooCrowded(const std::set<double>& chosen, double seconds, const PlayabilityLimits& limits) {
    const double minGap = limits.minSecondsBetweenCuts - roundingSeconds;
    const auto later = chosen.lower_bound(seconds);
    if (later != chosen.end() && *later - seconds < minGap) {
        return true;
    }
    if (later != chosen.begin() && seconds - *std::prev(later) < minGap) {
        return true;
    }
    // Every second that holds the new cut.
    std::vector<double> nearby(chosen.lower_bound(seconds - 1), chosen.upper_bound(seconds + 1));
    nearby.insert(std::ranges::lower_bound(nearby, seconds), seconds);
    return std::ranges::any_of(nearby, [&](double start) {
        const auto inWindow = std::ranges::count_if(nearby, [&](double cut) { return cut >= start && cut - start < 1 - roundingSeconds; });
        return inWindow > limits.maxCutsPerSecond;
    });
}

// The heaviest moments that one saber can play, in the order of their times.
std::vector<Moment> playableMoments(std::vector<Moment> moments, const PlayabilityLimits& limits) {
    std::ranges::stable_sort(moments, std::ranges::greater{}, &Moment::weight);
    std::set<double> chosen;
    std::vector<Moment> kept;
    for (const Moment& moment : moments) {
        if (!isTooCrowded(chosen, moment.seconds, limits)) {
            chosen.insert(moment.seconds);
            kept.push_back(moment);
        }
    }
    std::ranges::sort(kept, {}, &Moment::seconds);
    return kept;
}

int mirroredDirection(int direction) {
    constexpr std::array<int, directionCount> mirrored{Up, Down, Right, Left, UpRight, UpLeft, DownRight, DownLeft, Any};
    return mirrored[direction];
}

int directionDegrees(int direction) {
    constexpr std::array<int, 8> degrees{90, 270, 180, 0, 135, 45, 225, 315};
    return degrees[direction];
}

int degreesBetween(int first, int second) {
    const int difference = std::abs(directionDegrees(first) - directionDegrees(second));
    return std::min(difference, 360 - difference);
}

// Forehand strokes go down or across the body; backhand ones are their reverse.
std::array<int, 4> strokeDirections(Hand hand, bool isForehand) {
    int across = Left;
    if (hand == Hand::Left) {
        across = Right;
    }
    const std::array<int, 4> forehand{Down, DownLeft, DownRight, across};
    if (isForehand) {
        return forehand;
    }
    std::array<int, 4> backhand{};
    std::ranges::transform(forehand, backhand.begin(), oppositeDirection);
    return backhand;
}

bool isBackhand(Hand hand, int direction) {
    const std::array<int, 4> backhand = strokeDirections(hand, false);
    return std::ranges::find(backhand, direction) != backhand.end();
}

double cellDistance(const Note& first, const Note& second) {
    return std::hypot(first.column - second.column, first.row - second.row);
}

// Places the chosen notes one after another, each stroke the other way than the last.
class Saber {
public:
    Saber(const LevelObjects& level, const std::vector<PlayWall>& walls, const AccessibleOptions& options, const PlayabilityLimits& limits)
        : level(level), walls(walls), rises(chainRises(level)), hand(*options.oneHand), isSeated(options.isSeated), mask(limits) {}

    Note place(const Moment& moment) {
        const Note wanted = wantedNote(moment.source);
        if (!previous) {
            isForehand = !isBackhand(hand, wanted.direction);
        }
        const Note note = playableNote(wanted, moment.seconds);
        mask.record(hand, note, moment.seconds);
        remember(note);
        return note;
    }

private:
    // The source note as the chosen hand would cut it.
    Note wantedNote(std::size_t source) const {
        Note note = level.notes[source].note;
        if (level.notes[source].hand != hand) {
            note.column = columnCount - 1 - note.column;
            note.direction = mirroredDirection(note.direction);
        }
        return loweredForChain(withinReach(note, hand, isSeated), rises[source], isSeated);
    }

    // Nearest to the wanted cut first, which is turned round if the stroke goes the other way. Dots stay dots.
    std::vector<int> possibleDirections(int wanted) const {
        if (wanted == Any) {
            return {Any};
        }
        const std::array<int, 4> stroke = strokeDirections(hand, isForehand);
        int target = wanted;
        if (std::ranges::find(stroke, wanted) == stroke.end()) {
            target = oppositeDirection(wanted);
        }
        std::vector<int> directions;
        for (const int direction : stroke) {
            if (!previous || degreesBetween(direction, oppositeDirection(lastDirection)) <= maxTurnFromReturn) {
                directions.push_back(direction);
            }
        }
        std::ranges::stable_sort(directions, {}, [&](int direction) { return degreesBetween(direction, target); });
        return directions;
    }

    // Where the last note was cut; before the first one, where the saber is wanted.
    Note saberPosition(const Note& wanted) const {
        if (previous) {
            return *previous;
        }
        return wanted;
    }

    // Nearest to the wanted position first, then to where the saber is.
    std::vector<Note> possiblePositions(const Note& wanted) const {
        std::vector<Note> positions;
        for (int cell = 0; cell < columnCount * rowCount; cell++) {
            const Note position{.column = cell % columnCount, .row = cell / columnCount, .direction = Any};
            if (withinReach(position, hand, isSeated) == position) {
                positions.push_back(position);
            }
        }
        const Note from = saberPosition(wanted);
        std::ranges::stable_sort(
            positions, {}, [&](const Note& position) { return std::pair(cellDistance(position, wanted), cellDistance(position, from)); });
        return positions;
    }

    Note playableNote(const Note& wanted, double seconds) const {
        const std::vector<int> directions = possibleDirections(wanted.direction);
        for (Note note : possiblePositions(wanted)) {
            if (isInWall(walls, seconds, note)) {
                continue;
            }
            const auto fitting = std::ranges::find_if(
                directions, [&](int direction) { return mask.allows(hand, {note.column, note.row, direction}, seconds, std::nullopt); });
            if (fitting != directions.end()) {
                note.direction = *fitting;
                return note;
            }
        }
        Note dot = saberPosition(wanted);
        dot.direction = Any;
        return dot;
    }

    // A dot is cut on the way back.
    void remember(const Note& note) {
        if (note.direction != Any) {
            lastDirection = note.direction;
        } else if (previous) {
            lastDirection = oppositeDirection(lastDirection);
        } else if (!isForehand) {
            lastDirection = Up;
        }
        previous = note;
        isForehand = !isForehand;
    }

    const LevelObjects& level;
    const std::vector<PlayWall>& walls;
    std::vector<int> rises;
    Hand hand;
    bool isSeated;
    PlayabilityMask mask;
    std::optional<Note> previous;
    int lastDirection = Down;
    bool isForehand = true;
};

}

PlacedNotes oneHandedNotes(const LevelObjects& level, const std::vector<PlayWall>& walls, const AccessibleOptions& options,
                           Difficulty difficulty) {
    const PlayabilityLimits limits = oneSaberLimits(difficulty);
    PlacedNotes notes(level.notes.size());
    Saber saber(level, walls, options, limits);
    for (const Moment& moment : playableMoments(momentsOf(level, *options.oneHand), limits)) {
        notes[moment.source] = AdaptedNote{.hand = *options.oneHand, .note = saber.place(moment)};
    }
    return notes;
}

}
