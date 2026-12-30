#include "accessibility_notes.hpp"

#include <algorithm>
#include <cmath>

namespace autochart {
namespace {

// A note this soon after one of the other hand in the same cell cannot be seen in time.
constexpr double hiddenSeconds = 0.2;
constexpr double maxMoveCells = 1.5;

struct Taken {
    double seconds = 0;
    Hand hand = Hand::Left;
    Note note;
    int originalColumn = 0;
};

struct Request {
    std::size_t index = 0;
    Note wanted;
    bool isMoved = false;
};

bool isSameCell(const Note& first, const Note& second) {
    return first.column == second.column && first.row == second.row;
}

// Two hands that did not cross must not cross now.
bool isCrossed(const Taken& other, const PlayNote& note, int column) {
    const int before = note.note.column - other.originalColumn;
    return (column - other.note.column) * before < 0;
}

bool isBlocked(const Taken& other, const PlayNote& note, const Note& position) {
    const double gap = std::abs(note.seconds - other.seconds);
    const bool isAtOnce = gap < sameMomentSeconds;
    if (isAtOnce && other.hand != note.hand && isCrossed(other, note, position.column)) {
        return true;
    }
    const bool isHidden = gap < hiddenSeconds && other.hand != note.hand;
    return (isAtOnce || isHidden) && isSameCell(other.note, position);
}

// The nearest free position to the wanted one. A stack of one hand becomes a single note instead.
std::optional<Note> freePosition(const std::vector<Taken>& taken, const PlayNote& note, const Note& wanted) {
    const bool isStacked = std::ranges::any_of(taken, [&](const Taken& other) {
        return other.hand == note.hand && std::abs(note.seconds - other.seconds) < sameMomentSeconds && isSameCell(other.note, wanted);
    });
    if (isStacked) {
        return std::nullopt;
    }
    std::vector<Note> positions;
    for (int cell = 0; cell < columnCount * rowCount; cell++) {
        Note position = wanted;
        position.column = cell % columnCount;
        position.row = cell / columnCount;
        const bool isNear = std::hypot(position.column - wanted.column, position.row - wanted.row) <= maxMoveCells;
        if (isNear && withinReach(position, note.hand, true) == position) {
            positions.push_back(position);
        }
    }
    std::ranges::stable_sort(positions, {},
                             [&](const Note& position) { return std::hypot(position.column - wanted.column, position.row - wanted.row); });
    const auto free = std::ranges::find_if(positions, [&](const Note& position) {
        return std::ranges::none_of(taken, [&](const Taken& other) { return isBlocked(other, note, position); });
    });
    if (free == positions.end()) {
        return std::nullopt;
    }
    return *free;
}

// Notes that stay where they are take their places before those that move.
std::vector<Request> requests(const LevelObjects& level) {
    const std::vector<int> rises = chainRises(level);
    std::vector<Request> wanted;
    for (const std::size_t index : notesInTimeOrder(level)) {
        const PlayNote& note = level.notes[index];
        const Note reachable = loweredForChain(withinReach(note.note, note.hand, true), rises[index], true);
        wanted.push_back({.index = index, .wanted = reachable, .isMoved = !(reachable == note.note)});
    }
    std::ranges::stable_sort(wanted, {}, [&](const Request& request) {
        return std::pair(std::llround(level.notes[request.index].seconds / sameMomentSeconds), request.isMoved);
    });
    return wanted;
}

}

PlacedNotes seatedNotes(const LevelObjects& level) {
    PlacedNotes notes(level.notes.size());
    std::vector<Taken> taken;
    for (const Request& request : requests(level)) {
        const PlayNote& note = level.notes[request.index];
        std::optional<Note> position = request.wanted;
        if (request.isMoved) {
            position = freePosition(taken, note, request.wanted);
        }
        if (!position) {
            continue;
        }
        notes[request.index] = AdaptedNote{.hand = note.hand, .note = *position};
        taken.push_back({.seconds = note.seconds, .hand = note.hand, .note = *position, .originalColumn = note.note.column});
    }
    return notes;
}

}
