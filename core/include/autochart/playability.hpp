#pragma once

#include "autochart/chart.hpp"

#include <array>
#include <optional>
#include <vector>

namespace autochart {

struct PlayabilityLimits {
    // After this long a hand can start any cut.
    double resetFreeSeconds = 0;
    // From the natural return swing, which reverses the last cut.
    double maxTurnDegrees = 0;
    // Grid cells between two notes of one hand.
    double maxCellsPerSecond = 0;
    // Both count the cuts of one hand.
    double minSecondsBetweenCuts = 0;
    int maxCutsPerSecond = 0;
};

// Tracks each hand's last cut and rejects notes that would not be playable. The rules are those of
// beat_saber_model/playability.py, whose limits are fitted on human charts, and that no note hides behind one of
// the other hand.
class PlayabilityMask {
public:
    explicit PlayabilityMask(const PlayabilityLimits& limits);

    // Whether the hand has had enough time since its last cuts for any note at all.
    bool isReady(Hand hand, double timeSeconds) const;

    bool allows(Hand hand, const Note& note, double timeSeconds, const std::optional<Note>& otherHandNote) const;

    // The dot note nearest to the hand, for when everything else is rejected.
    Note fallbackNote(Hand hand, double timeSeconds, const std::optional<Note>& otherHandNote) const;

    void record(Hand hand, const Note& note, double timeSeconds);

private:
    struct LastCut {
        Note note;
        // Any while the hand has only cut dots.
        int direction = Any;
        double timeSeconds = 0;
    };

    const std::optional<LastCut>& lastCutOf(Hand hand) const;
    bool forcesReset(const LastCut& last, const Note& note, double timeSeconds) const;
    bool movesTooFast(const LastCut& last, const Note& note, double timeSeconds) const;
    bool isHidden(Hand hand, const Note& note, double timeSeconds) const;

    PlayabilityLimits limits;
    std::array<std::optional<LastCut>, 2> lastCuts;
    // Each hand's cuts of the last second.
    std::array<std::vector<double>, 2> recentCutSeconds;
};

int oppositeDirection(int direction);

}
