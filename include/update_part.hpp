#pragma once

#include "UnityEngine/Transform.hpp"

// The card above the ways of playing that offers a newer version of the mod. Hidden while there is none.
// Main thread only.
namespace autochart {

void buildUpdatePart(UnityEngine::Transform* root);
void showUpdatePart();
// Runs every frame while the menu is open.
void animateUpdatePart();

}
