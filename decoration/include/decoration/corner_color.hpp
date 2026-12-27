#pragma once

#include <cstdint>

namespace autochart {

// How the game's meshes store the colour of a corner.
struct Color8 {
    std::uint8_t red = 0;
    std::uint8_t green = 0;
    std::uint8_t blue = 0;
    std::uint8_t alpha = 0;

    bool operator==(const Color8&) const = default;
};

}
