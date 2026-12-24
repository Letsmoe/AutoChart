#pragma once

#include "autochart/light_show.hpp"
#include "autochart/song_plan.hpp"

#include <vector>

namespace autochart {

// The back lights of the whole song. They colour the air all around the player, so they only ever fade slowly.
std::vector<LightEvent> backgroundGlow(const SongPlan& plan, int framesPerSecond);

}
