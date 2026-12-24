#pragma once

#include "autochart/group_lights.hpp"
#include "autochart/light_show.hpp"
#include "autochart/song_plan.hpp"

#include <vector>

namespace autochart {

// The light groups of the Dragons 2.0 stage, by the game's numbers.
namespace dragons {

enum Group {
    RingFrames = 0,
    RingLamps = 1,
    FloorTiles = 2,
    BigRings = 3,
    Spotlights = 4,
    RunwayLeft = 5,
    RunwayRight = 6,
    ParticlesLeft = 7,
    ParticlesRight = 8,
    LasersBottomLeft = 9,
    LasersTopLeft = 10,
    LasersTopRight = 11,
    LasersBottomRight = 12,
};

// Types of basic events.
enum Light {
    InnerEdgeLeft = 0,
    InnerEdgeRight = 1,
    OuterEdgeLeft = 2,
    OuterEdgeRight = 3,
    Chevron = 4,
    Air = 6,
};

}

// A light show on the beats that the plan was made with, for the Dragons 2.0 stage: the edges of the track pulse, fans of lasers open, and
// drops bring the rings.
GroupLights dragonsShow(const SongPlan& plan, const std::vector<int>& beats, int framesPerSecond);

}
