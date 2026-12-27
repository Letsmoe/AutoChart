#pragma once

#include "decoration/light_elements.hpp"

namespace autochart {

// What the rings and lasers of the stage do, in degrees. Empty on stages without them.
struct StageTurns {
    // The nearest ring first.
    std::vector<float> rings;
    std::vector<float> leftLasers;
    std::vector<float> rightLasers;
};

// A copy's place among all on its side of the lane.
struct CopyPlace {
    int index = 0;
    int count = 1;
};

inline constexpr Affine acrossTheLane{-1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

// Where a motion has got to at a beat.
Affine movement(const Motion& motion, double beat, const CopyPlace& copy, const StageTurns& turns);

}
