#pragma once

#include "UnityEngine/Transform.hpp"

#include <functional>

// What levels are made with: the switches for their parts and the stage. Main thread only.
namespace autochart {

// onChange is called before a choice takes effect.
void buildLevelOptions(UnityEngine::Transform* root, const std::function<void()>& onChange);

}
