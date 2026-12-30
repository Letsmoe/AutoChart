#pragma once

#include "bsml/shared/BSML.hpp"

#include "UnityEngine/Transform.hpp"

#include <functional>
#include <optional>

// The menu's cards and list for a workout: what is wished for, and the levels as they are played one after the
// other, also those of a playlist. Main thread only.
namespace autochart {

// onChanged is called when the card or the list's rows have to be shown again.
void buildWorkoutCard(UnityEngine::Transform* root, const std::function<void()>& onChanged);
// Opens or closes what is wished for. A running workout stays.
void toggleWorkoutSetup();
void closeWorkoutSetup();
// Whether the card and the list are the workout's.
bool isWorkoutShown();

void showWorkoutCard();
void hideWorkoutCard();
// Runs every frame while the menu is open.
void animateWorkoutCard();

ListW<BSML::CustomCellInfo*> workoutRows();
std::optional<int> selectedWorkoutRow();

}
