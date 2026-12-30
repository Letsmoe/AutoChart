#pragma once

#include "HMUI/TextSegmentedControl.hpp"
#include "UnityEngine/Transform.hpp"
#include "bsml/shared/BSML/Components/Settings/SliderSetting.hpp"

#include <functional>
#include <memory>

// What levels are made with: the difficulty, the switches for their parts and the stage. Main thread only.
namespace autochart {

// onChange is called before a choice takes effect.
void buildLevelOptions(UnityEngine::Transform* root, const std::function<void()>& onChange);

// The difficulty that new levels get, and how many notes per second.
struct DifficultyChoice {
    UnityW<HMUI::TextSegmentedControl> difficulties;
    UnityW<BSML::SliderSetting> density;

    // Another card may have changed it.
    void show();
};

// Where a card has its difficulties. onChange is called before a choice takes effect.
std::shared_ptr<DifficultyChoice> addDifficultyChoice(UnityEngine::Transform* root, const std::function<void()>& onChange);

}
