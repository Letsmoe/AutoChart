#pragma once

#include "bsml/shared/BSML.hpp"

#include "UnityEngine/Transform.hpp"

#include <optional>

// The menu's page with the levels from the site. Main thread only.
namespace autochart {

void buildCommunityCard(UnityEngine::Transform* root);
void showCommunityCard();
void hideCommunityCard();
void clearCommunityNotice();
// Runs every frame while the card is shown.
void animateCommunityCard();

// The levels, and a last row that tells how the search is going. Selects the first level if none is.
ListW<BSML::CustomCellInfo*> communityRows();
// Empty if the selected level is not among the rows.
std::optional<int> selectedCommunityRow();
void selectCommunityRow(int row);

}
