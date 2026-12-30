#pragma once

#include <filesystem>
#include <string>

namespace autochart {

// An image with the player's first letter on a coloured circle, drawn when it is first needed. The mod's own cover
// if it cannot be drawn.
std::filesystem::path playerPictureFile(const std::string& name, const std::string& playerId);

}
