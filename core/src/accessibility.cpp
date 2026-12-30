#include "autochart/accessibility.hpp"

#include "accessibility_notes.hpp"
#include "autochart/extra_rules.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>

namespace autochart {
namespace {

constexpr int framesPerSecond = 100;
constexpr int seatedTopRow = 1;
constexpr int firstCentreColumn = 1;
constexpr int lastCentreColumn = 2;
// Walls from this row up leave room below them.
constexpr int headRow = 1;
// Time around a wall in which no note goes into it.
constexpr double wallClearanceSeconds = 0.1;
constexpr double sameTimeSeconds = 0.001;

bool coversCentre(const PlayWall& wall) {
    return wall.column <= lastCentreColumn && wall.column + wall.width - 1 >= firstCentreColumn;
}

bool isWallKept(const PlayWall& wall, const AccessibleOptions& options) {
    if (!coversCentre(wall)) {
        return true;
    }
    if (options.isSeated) {
        return false;
    }
    return !options.isWithoutCrouching || wall.row < headRow;
}

std::vector<bool> keptWalls(const std::vector<PlayWall>& walls, const AccessibleOptions& options) {
    std::vector<bool> kept;
    for (const PlayWall& wall : walls) {
        kept.push_back(isWallKept(wall, options));
    }
    return kept;
}

std::vector<PlayWall> remainingWalls(const std::vector<PlayWall>& walls, const std::vector<bool>& kept) {
    std::vector<PlayWall> remaining;
    for (std::size_t index = 0; index < walls.size(); index++) {
        if (kept[index]) {
            remaining.push_back(walls[index]);
        }
    }
    return remaining;
}

PlacedNotes unchangedNotes(const LevelObjects& level) {
    PlacedNotes notes;
    for (const PlayNote& note : level.notes) {
        notes.push_back(AdaptedNote{.hand = note.hand, .note = note.note});
    }
    return notes;
}

PlacedNotes placedNotes(const LevelObjects& level, const std::vector<PlayWall>& walls, const AccessibleOptions& options,
                        Difficulty difficulty) {
    if (options.oneHand) {
        return oneHandedNotes(level, walls, options, difficulty);
    }
    if (options.isSeated) {
        return seatedNotes(level);
    }
    return unchangedNotes(level);
}

int frameOf(double seconds) {
    return static_cast<int>(std::lround(seconds * framesPerSecond));
}

// One instant for every remaining note, so that the rules of extras see where the sabers go.
class Path {
public:
    Path(const LevelObjects& level, const PlacedNotes& notes) : positions(level.notes.size()) {
        for (const std::size_t index : notesInTimeOrder(level)) {
            add(level.notes[index].seconds, index, notes[index]);
        }
    }

    const std::vector<Instant>& all() const {
        return instants;
    }

    std::optional<std::size_t> instantOf(std::size_t note) const {
        return positions[note];
    }

    // Whether no other note of the hand comes in between.
    bool isNext(std::size_t head, std::size_t tail, Hand hand) const {
        for (std::size_t index = head + 1; index < instants.size(); index++) {
            if (hasNote(instants[index], hand)) {
                return index == tail;
            }
        }
        return false;
    }

private:
    static bool hasNote(const Instant& instant, Hand hand) {
        if (hand == Hand::Left) {
            return instant.left.has_value();
        }
        return instant.right.has_value();
    }

    void add(double seconds, std::size_t index, const std::optional<AdaptedNote>& note) {
        if (!note) {
            return;
        }
        Instant instant{.frame = frameOf(seconds), .left = {}, .right = {}};
        if (note->hand == Hand::Left) {
            instant.left = note->note;
        } else {
            instant.right = note->note;
        }
        positions[index] = instants.size();
        instants.push_back(instant);
    }

    std::vector<Instant> instants;
    std::vector<std::optional<std::size_t>> positions;
};

struct SliderNotes {
    std::optional<std::size_t> head;
    std::optional<std::size_t> tail;
};

SliderNotes notesOf(const LevelObjects& level, const PlaySlider& slider) {
    SliderNotes ends{.head = noteAt(level, slider.hand, slider.headSeconds, slider.head), .tail = {}};
    if (!slider.isChain) {
        ends.tail = noteAt(level, slider.hand, slider.tailSeconds, slider.tail);
    }
    return ends;
}

// Sliders adapted one after another, as the rules of extras need them.
class Sliders {
public:
    Sliders(const LevelObjects& level, const AccessibleOptions& options, AdaptedLevel& adapted)
        : level(level), options(options), adapted(adapted), path(level, adapted.notes), rules(path.all(), framesPerSecond) {}

    // Arcs come first: a chain must not start where one does.
    void adaptAll() {
        adapted.sliders.resize(level.sliders.size());
        for (std::size_t index = 0; index < level.sliders.size(); index++) {
            adaptUnlessChain(index);
        }
        for (std::size_t index = 0; index < level.sliders.size(); index++) {
            adaptIfChain(index);
        }
    }

    ExtraRules& extraRules() {
        return rules;
    }

private:
    void adaptUnlessChain(std::size_t index) {
        if (!level.sliders[index].isChain) {
            adapted.sliders[index] = adaptedArc(level.sliders[index]);
        }
    }

    void adaptIfChain(std::size_t index) {
        if (level.sliders[index].isChain) {
            adapted.sliders[index] = adaptedChain(level.sliders[index]);
        }
    }

    // An end without a note only stays while both hands play.
    std::optional<AdaptedSlider> arcWithoutNote(const PlaySlider& slider) const {
        if (options.oneHand) {
            return std::nullopt;
        }
        return AdaptedSlider{.hand = slider.hand,
                             .head = withinReach(slider.head, slider.hand, options.isSeated),
                             .tail = withinReach(slider.tail, slider.hand, options.isSeated)};
    }

    std::optional<AdaptedSlider> adaptedArc(const PlaySlider& slider) {
        const SliderNotes ends = notesOf(level, slider);
        if (!ends.head || !ends.tail) {
            return arcWithoutNote(slider);
        }
        std::optional<AdaptedNote>& head = adapted.notes[*ends.head];
        std::optional<AdaptedNote>& tail = adapted.notes[*ends.tail];
        if (!head || !tail) {
            return std::nullopt;
        }
        const std::size_t headInstant = *path.instantOf(*ends.head);
        const bool isFollowable = path.isNext(headInstant, *path.instantOf(*ends.tail), head->hand);
        if (options.oneHand && !isFollowable) {
            return std::nullopt;
        }
        if (isFollowable) {
            rules.addArc(headInstant, head->hand);
        }
        head->isArcHead = true;
        tail->isArcTail = true;
        return AdaptedSlider{.hand = head->hand, .head = head->note, .tail = tail->note};
    }

    bool isReachableRow(int row) const {
        return !options.isSeated || row <= seatedTopRow;
    }

    // The longest chain along the new cut that the rules allow.
    std::optional<Note> oneHandedTail(const PlaySlider& slider, std::size_t head, const AdaptedNote& note) const {
        const int length = std::max(std::abs(slider.tail.column - slider.head.column), std::abs(slider.tail.row - slider.head.row));
        for (int cells = length; cells > 0; cells--) {
            if (isReachableRow(chainTail(note.note, cells).row) && rules.allowsChain(*path.instantOf(head), note.hand, cells)) {
                return chainTail(note.note, cells);
            }
        }
        return std::nullopt;
    }

    // The original shape, moved along with its head.
    std::optional<Note> movedTail(const PlaySlider& slider, const AdaptedNote& note) const {
        Note tail = slider.tail;
        tail.column += note.note.column - slider.head.column;
        tail.row += note.note.row - slider.head.row;
        if (options.isSeated) {
            tail = withinReach(tail, note.hand, true);
        }
        if (tail.column == note.note.column && tail.row == note.note.row) {
            return std::nullopt;
        }
        return tail;
    }

    std::optional<Note> chainEnd(const PlaySlider& slider, std::size_t head, const AdaptedNote& note) const {
        if (options.oneHand) {
            return oneHandedTail(slider, head, note);
        }
        if (options.isSeated) {
            return movedTail(slider, note);
        }
        return slider.tail;
    }

    std::optional<AdaptedSlider> adaptedChain(const PlaySlider& slider) {
        const std::optional<std::size_t> head = notesOf(level, slider).head;
        if (!head || !adapted.notes[*head]) {
            return std::nullopt;
        }
        AdaptedNote& note = *adapted.notes[*head];
        const std::optional<Note> tail = chainEnd(slider, *head, note);
        if (!tail) {
            return std::nullopt;
        }
        note.isChainHead = true;
        return AdaptedSlider{.hand = note.hand, .head = note.note, .tail = *tail};
    }

    const LevelObjects& level;
    const AccessibleOptions& options;
    AdaptedLevel& adapted;
    Path path;
    ExtraRules rules;
};

// Bombs that the moved sabers would run into go away.
std::vector<bool> keptBombs(const std::vector<PlayBomb>& bombs, const AccessibleOptions& options, const ExtraRules& rules) {
    std::vector<bool> kept;
    for (const PlayBomb& bomb : bombs) {
        kept.push_back(!options.changesNotes() || rules.allowsBomb(frameOf(bomb.seconds), bomb.column, bomb.row));
    }
    return kept;
}

int notesBelow(const LevelObjects& level, const PlacedNotes& notes, std::size_t index) {
    int below = 0;
    for (std::size_t other = 0; other < notes.size(); other++) {
        const bool isAtOnce = std::abs(level.notes[other].seconds - level.notes[index].seconds) < sameTimeSeconds;
        if (isAtOnce && notes[other] && notes[other]->note.column == notes[index]->note.column &&
            notes[other]->note.row < notes[index]->note.row) {
            below++;
        }
    }
    return below;
}

void setNeighbourTimes(const LevelObjects& level, PlacedNotes& notes) {
    std::array<std::optional<std::size_t>, 2> previous;
    for (const std::size_t index : notesInTimeOrder(level)) {
        if (!notes[index]) {
            continue;
        }
        std::optional<std::size_t>& last = previous[static_cast<std::size_t>(notes[index]->hand)];
        if (last) {
            const double gap = level.notes[index].seconds - level.notes[*last].seconds;
            notes[index]->secondsSinceLast = gap;
            notes[*last]->secondsToNext = gap;
        }
        last = index;
    }
}

void setJumpLayers(const LevelObjects& level, PlacedNotes& notes) {
    for (std::size_t index = 0; index < notes.size(); index++) {
        if (notes[index]) {
            notes[index]->jumpLayer = notesBelow(level, notes, index);
        }
    }
}

}

bool AccessibleOptions::any() const {
    return changesNotes() || isWithoutCrouching;
}

bool AccessibleOptions::changesNotes() const {
    return oneHand || isSeated;
}

std::string optionsText(const AccessibleOptions& options) {
    std::string text;
    if (options.oneHand == Hand::Left) {
        text += " left";
    }
    if (options.oneHand == Hand::Right) {
        text += " right";
    }
    if (options.isSeated) {
        text += " seated";
    }
    if (options.isWithoutCrouching) {
        text += " standing";
    }
    if (text.empty()) {
        return text;
    }
    return text.substr(1);
}

AccessibleOptions optionsNamed(const std::string& text) {
    AccessibleOptions options;
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        if (word == "left") {
            options.oneHand = Hand::Left;
        }
        if (word == "right") {
            options.oneHand = Hand::Right;
        }
        options.isSeated = options.isSeated || word == "seated";
        options.isWithoutCrouching = options.isWithoutCrouching || word == "standing";
    }
    return options;
}

std::vector<std::size_t> notesInTimeOrder(const LevelObjects& level) {
    std::vector<std::size_t> order(level.notes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, {}, [&](std::size_t index) { return level.notes[index].seconds; });
    return order;
}

std::optional<std::size_t> noteAt(const LevelObjects& level, Hand hand, double seconds, const Note& note) {
    for (std::size_t index = 0; index < level.notes.size(); index++) {
        const PlayNote& candidate = level.notes[index];
        const bool isThere = candidate.note.column == note.column && candidate.note.row == note.row;
        if (isThere && candidate.hand == hand && std::abs(candidate.seconds - seconds) < sameTimeSeconds) {
            return index;
        }
    }
    return std::nullopt;
}

bool isInWall(const std::vector<PlayWall>& walls, double seconds, const Note& note) {
    return std::ranges::any_of(walls, [&](const PlayWall& wall) {
        const bool isThen =
            seconds >= wall.seconds - wallClearanceSeconds && seconds <= wall.seconds + wall.duration + wallClearanceSeconds;
        const bool isInColumns = note.column >= wall.column && note.column < wall.column + wall.width;
        return isThen && isInColumns && note.row >= wall.row && note.row < wall.row + wall.height;
    });
}

Note withinReach(const Note& note, Hand hand, bool isSeated) {
    int firstColumn = 0;
    if (hand == Hand::Right) {
        firstColumn = 1;
    }
    int topRow = rowCount - 1;
    if (isSeated) {
        topRow = seatedTopRow;
    }
    Note reachable = note;
    reachable.column = std::clamp(note.column, firstColumn, firstColumn + columnCount - 2);
    reachable.row = std::clamp(note.row, 0, topRow);
    return reachable;
}

std::vector<int> chainRises(const LevelObjects& level) {
    std::vector<int> rises(level.notes.size(), 0);
    for (const PlaySlider& slider : level.sliders) {
        if (!slider.isChain) {
            continue;
        }
        if (const std::optional<std::size_t> head = noteAt(level, slider.hand, slider.headSeconds, slider.head)) {
            rises[*head] = slider.tail.row - slider.head.row;
        }
    }
    return rises;
}

Note loweredForChain(Note note, int rise, bool isSeated) {
    if (isSeated) {
        note.row = std::max(0, std::min(note.row, seatedTopRow - rise));
    }
    return note;
}

AdaptedLevel adaptLevel(const LevelObjects& level, const AccessibleOptions& options, Difficulty difficulty) {
    AdaptedLevel adapted;
    adapted.walls = keptWalls(level.walls, options);
    adapted.notes = placedNotes(level, remainingWalls(level.walls, adapted.walls), options, difficulty);
    Sliders sliders(level, options, adapted);
    sliders.adaptAll();
    adapted.bombs = keptBombs(level.bombs, options, sliders.extraRules());
    setNeighbourTimes(level, adapted.notes);
    setJumpLayers(level, adapted.notes);
    return adapted;
}

}
