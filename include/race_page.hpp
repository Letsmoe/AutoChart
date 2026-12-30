#pragma once

#include "autochart/community_levels.hpp"

#include "UnityEngine/Transform.hpp"

#include <functional>

// Takes the place of a site level's card to choose whom to race. Main thread only.
namespace autochart {

void addRacePart(UnityEngine::Transform* root);
// Asks the site whom the player may race. onClose is called when the player is done.
void openRacePage(const CommunityLevel& level, Difficulty difficulty, const std::function<void()>& onClose);
void showRacePage();
void setRacePageShown(bool isShown);

}
