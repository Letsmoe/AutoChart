#pragma once

#include "HMUI/ViewController.hpp"

#include <functional>

// The choice of one hand, sitting and not crouching, in the game's level setup and beside the mod's songs.
// Main thread only.
namespace autochart {

// Adds the choice to the setup beside the game's level lists.
void registerAccessibilityTab();

HMUI::ViewController* createAccessibilityPanel();

// Shows the current choice on the mod's panel, which may have changed in the game's level setup.
void showAccessibilityPanel();

// Called after the player changed something.
void setAccessibilityListener(const std::function<void()>& listener);

}
