#pragma once

#include "autochart/extras.hpp"

#include <array>
#include <optional>
#include <span>
#include <vector>

namespace autochart {

enum class WallKind {
    // In the outer lane, above the notes.
    High,
    // In the outer lane at full height.
    Full,
    // Over the outer and the centre lane of its side: the player leans away.
    Lean,
};

// Keeps a finished chart playable while arcs, chains, bombs and walls are added in time order.
class ExtraRules {
public:
    ExtraRules(std::span<const Instant> instants, int framesPerSecond);

    // An arc from this instant to the hand's next note, which has to come within maxFrames.
    bool allowsArc(std::size_t instant, Hand hand, int maxFrames) const;
    bool allowsChain(std::size_t instant, Hand hand, int cells) const;
    bool allowsBomb(int frame, int column, int row) const;
    bool allowsWall(int frame, Hand side, WallKind kind, double seconds) const;

    void addArc(std::size_t instant, Hand hand);
    void addChain(std::size_t instant, Hand hand, int cells);
    void addBomb(int frame, int column, int row);
    void addWall(int frame, Hand side, WallKind kind, double seconds);

    const ChartExtras& extras() const {
        return added;
    }

private:
    std::optional<std::size_t> nextNote(std::size_t instant, Hand hand) const;
    int framesOf(double seconds) const;
    bool isOnSaberPath(int frame, int column, int row) const;
    bool isOnArc(int frame, int column, int row) const;

    std::span<const Instant> instants;
    int framesPerSecond;
    ChartExtras added;
    // When the latest wall of each side ends, and the latest one over a centre lane.
    std::array<int, 2> wallEndFrames;
    std::array<int, 2> leanEndFrames;
};

// The wall's shape in the game's grid.
Wall wallOf(int frame, Hand side, WallKind kind, double seconds);

// The last cell of a chain.
Note chainTail(const Note& head, int cells);

}
