#pragma once

#include "UnityEngine/Transform.hpp"

#include <functional>
#include <string>

// The part of a community level's card that makes the link with which the player dares a friend. Main thread only.
namespace autochart {

// onBack is called when the player leaves it.
void addDarePart(UnityEngine::Transform* root, const std::function<void()>& onBack);
// For the play whose link is made.
void openDarePart(const std::string& playId);
void setDarePartShown(bool isShown);

}
