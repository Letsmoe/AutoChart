#pragma once

#include "UnityEngine/Transform.hpp"

// The player's account on the panel beside the songs. Main thread only.
namespace autochart {

void buildAccountSection(UnityEngine::Transform* root);
void showAccountSection();
// Runs every frame while the menu is open.
void animateAccountSection();

}
