#pragma once

#include "autochart/group_lights.hpp"

#include <nlohmann/json.hpp>

namespace autochart {

// The lights in the entries of a version 3 difficulty file: "events", "colorChanges" of the pair of colours, and the
// "colors", "turns" and "moves" of the lamp groups.
nlohmann::ordered_json lightsJson(const GroupLights& lights, double beatsPerSecond, int framesPerSecond);

}
