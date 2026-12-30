#pragma once

#include <cstdint>
#include <string>

namespace autochart {

// What stands for a player in lists: their first letter on a coloured circle.
struct PlayerPicture {
    char32_t letter = U'?';
    // Alpha, red, green and blue, one byte each. Stays the same when the player changes their name.
    std::uint32_t color = 0;
};

// The name is UTF-8.
PlayerPicture playerPicture(const std::string& name, const std::string& playerId);

}
