#pragma once

#include "autochart/community_levels.hpp"

#include <functional>
#include <string>

// Playing one of the site's levels against the ghost that the player chose for it. Main thread only.
namespace autochart {

// Such as "vs Mia"; empty if nobody is raced.
std::string opponentText(const CommunityLevel& level, Difficulty difficulty);
// Starts the installed level once the ghost is there, if one is raced. Tells what it waits for and why it failed.
void playAgainstGhost(const CommunityLevel& level, Difficulty difficulty, const std::function<void(const std::string&)>& onNotice);

}
