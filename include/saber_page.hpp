#pragma once

#include "bsml/shared/BSML.hpp"

#include "UnityEngine/Transform.hpp"

#include <optional>
#include <string>

// The menu's page where the player chooses what to hold. Main thread only.
namespace autochart {

void buildSaberCard(UnityEngine::Transform* root);
void showSaberCard();
void hideSaberCard();
// Runs every frame while the card is shown.
void animateSaberCard();

// Also shows the sabers on the headset whose names contain the text.
void searchSabers(const std::string& query);
// The sabers, and a last row that tells how the search on the site is going.
ListW<BSML::CustomCellInfo*> saberRows();
// Empty if the selected saber is not among the rows.
std::optional<int> selectedSaberRow();
void selectSaberRow(int row);

}
