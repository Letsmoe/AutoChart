#include "autochart/extra_rules.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace autochart {
namespace {

// Human maps put 3 % of their bombs on a saber's path within 0.15 s of the cut.
constexpr double saberPathSeconds = 0.2;
// Cells before and behind a note, along its cut, that the saber passes.
constexpr int approachCells = 1;
constexpr int followThroughCells = 2;
constexpr double wallClearanceSeconds = 0.1;
constexpr double leanChangeSeconds = 0.5;
// The next cut of the hand needs time after the longer swing through a chain.
constexpr double afterChainSeconds = 0.25;
// Rows from here up are where a high wall is.
constexpr int highWallRow = 2;
constexpr int longAgo = -1'000'000;

struct Step {
    int columns = 0;
    int rows = 0;
};

Step stepAlong(int direction) {
    constexpr std::array<Step, 8> steps{{{0, 1}, {0, -1}, {-1, 0}, {1, 0}, {-1, 1}, {1, 1}, {-1, -1}, {1, -1}}};
    return steps[direction];
}

const std::optional<Note>& noteOf(const Instant& instant, Hand hand) {
    if (hand == Hand::Left) {
        return instant.left;
    }
    return instant.right;
}

bool isInGrid(const Note& note) {
    return note.column >= 0 && note.column < columnCount && note.row >= 0 && note.row < rowCount;
}

bool passes(const Note& note, int column, int row) {
    if (note.direction == Any) {
        return std::abs(note.column - column) <= 1 && std::abs(note.row - row) <= 1;
    }
    const Step step = stepAlong(note.direction);
    for (int cell = -approachCells; cell <= followThroughCells; cell++) {
        if (note.column + cell * step.columns == column && note.row + cell * step.rows == row) {
            return true;
        }
    }
    return false;
}

bool passes(const std::optional<Note>& note, int column, int row) {
    return note && passes(*note, column, row);
}

bool covers(const Wall& wall, int column, int row) {
    return column >= wall.column && column < wall.column + wall.width && row >= wall.row;
}

bool covers(const Wall& wall, const std::optional<Note>& note) {
    return note && covers(wall, note->column, note->row);
}

bool isBetween(int value, int first, int second) {
    return value >= std::min(first, second) && value <= std::max(first, second);
}

std::size_t indexOf(Hand hand) {
    return static_cast<std::size_t>(hand);
}

Hand otherSide(Hand side) {
    if (side == Hand::Left) {
        return Hand::Right;
    }
    return Hand::Left;
}

// The instants from firstFrame to lastFrame.
std::span<const Instant> between(std::span<const Instant> instants, int firstFrame, int lastFrame) {
    const auto first = std::lower_bound(instants.begin(), instants.end(), firstFrame,
                                        [](const Instant& instant, int frame) { return instant.frame < frame; });
    const auto end =
        std::upper_bound(first, instants.end(), lastFrame, [](int frame, const Instant& instant) { return frame < instant.frame; });
    return {first, end};
}

}

ExtraRules::ExtraRules(std::span<const Instant> instants, int framesPerSecond)
    : instants(instants), framesPerSecond(framesPerSecond), wallEndFrames{longAgo, longAgo}, leanEndFrames{longAgo, longAgo} {}

bool ExtraRules::allowsArc(std::size_t instant, Hand hand, int maxFrames) const {
    const std::optional<std::size_t> next = nextNote(instant, hand);
    return noteOf(instants[instant], hand) && next && instants[*next].frame - instants[instant].frame <= maxFrames;
}

bool ExtraRules::allowsChain(std::size_t instant, Hand hand, int cells) const {
    const Instant& at = instants[instant];
    const std::optional<Note>& head = noteOf(at, hand);
    if (!head || head->direction == Any || !isInGrid(chainTail(*head, cells))) {
        return false;
    }
    const std::optional<std::size_t> next = nextNote(instant, hand);
    if (next && instants[*next].frame - at.frame < framesOf(afterChainSeconds)) {
        return false;
    }
    const bool startsArc = std::ranges::any_of(added.arcs, [&](const Arc& arc) { return arc.hand == hand && arc.head == instant; });
    const std::optional<Note>& other = noteOf(at, otherSide(hand));
    const Step step = stepAlong(head->direction);
    const bool runsIntoOther = other && isBetween(other->column, head->column, head->column + cells * step.columns) &&
                               isBetween(other->row, head->row, head->row + cells * step.rows);
    return !startsArc && !runsIntoOther;
}

bool ExtraRules::allowsBomb(int frame, int column, int row) const {
    const bool isInWall = std::ranges::any_of(added.walls, [&](const Wall& wall) {
        return frame >= wall.frame && frame <= wall.frame + framesOf(wall.seconds) && covers(wall, column, row);
    });
    return !isInWall && !isOnSaberPath(frame, column, row) && !isOnArc(frame, column, row);
}

bool ExtraRules::allowsWall(int frame, Hand side, WallKind kind, double seconds) const {
    if (frame <= wallEndFrames[indexOf(side)]) {
        return false;
    }
    // The player needs time to lean from one side to the other.
    if (kind == WallKind::Lean && frame - leanEndFrames[indexOf(otherSide(side))] < framesOf(leanChangeSeconds)) {
        return false;
    }
    const Wall wall = wallOf(frame, side, kind, seconds);
    const int clearance = framesOf(wallClearanceSeconds);
    const int endFrame = frame + framesOf(seconds);
    const bool holdsNote = std::ranges::any_of(between(instants, frame - clearance, endFrame + clearance), [&](const Instant& instant) {
        return covers(wall, instant.left) || covers(wall, instant.right);
    });
    const bool holdsBomb = std::ranges::any_of(added.bombs, [&](const Bomb& bomb) {
        return bomb.frame >= frame && bomb.frame <= endFrame && covers(wall, bomb.column, bomb.row);
    });
    return !holdsNote && !holdsBomb;
}

void ExtraRules::addArc(std::size_t instant, Hand hand) {
    added.arcs.push_back(Arc{hand, instant, *nextNote(instant, hand)});
}

void ExtraRules::addChain(std::size_t instant, Hand hand, int cells) {
    added.chains.push_back(Chain{hand, instant, cells});
}

void ExtraRules::addBomb(int frame, int column, int row) {
    added.bombs.push_back(Bomb{frame, column, row});
}

void ExtraRules::addWall(int frame, Hand side, WallKind kind, double seconds) {
    const int endFrame = frame + framesOf(seconds);
    added.walls.push_back(wallOf(frame, side, kind, seconds));
    wallEndFrames[indexOf(side)] = endFrame;
    if (kind == WallKind::Lean) {
        leanEndFrames[indexOf(side)] = endFrame;
    }
}

std::optional<std::size_t> ExtraRules::nextNote(std::size_t instant, Hand hand) const {
    for (std::size_t index = instant + 1; index < instants.size(); index++) {
        if (noteOf(instants[index], hand)) {
            return index;
        }
    }
    return std::nullopt;
}

int ExtraRules::framesOf(double seconds) const {
    return static_cast<int>(std::lround(seconds * framesPerSecond));
}

bool ExtraRules::isOnSaberPath(int frame, int column, int row) const {
    const int reach = framesOf(saberPathSeconds);
    return std::ranges::any_of(between(instants, frame - reach, frame + reach), [&](const Instant& instant) {
        return passes(instant.left, column, row) || passes(instant.right, column, row);
    });
}

bool ExtraRules::isOnArc(int frame, int column, int row) const {
    return std::ranges::any_of(added.arcs, [&](const Arc& arc) {
        const Instant& head = instants[arc.head];
        const Instant& tail = instants[arc.tail];
        const Note& from = *noteOf(head, arc.hand);
        const Note& to = *noteOf(tail, arc.hand);
        return isBetween(frame, head.frame, tail.frame) && isBetween(column, from.column, to.column) && isBetween(row, from.row, to.row);
    });
}

Wall wallOf(int frame, Hand side, WallKind kind, double seconds) {
    Wall wall{.frame = frame, .seconds = seconds, .column = 0, .row = 0, .width = 1, .height = 5};
    if (kind == WallKind::High) {
        wall.row = highWallRow;
        wall.height = 3;
    }
    if (kind == WallKind::Lean) {
        wall.width = 2;
    }
    if (side == Hand::Right) {
        wall.column = columnCount - wall.width;
    }
    return wall;
}

Note chainTail(const Note& head, int cells) {
    const Step step = stepAlong(head.direction);
    return Note{.column = head.column + cells * step.columns, .row = head.row + cells * step.rows, .direction = head.direction};
}

}
