#pragma once

#include "autochart/community_levels.hpp"

#include "bsml/shared/BSML.hpp"

#include "UnityEngine/Transform.hpp"

#include <optional>

// The menu's page with the levels from the site. Main thread only.
namespace autochart {

void buildCommunityCard(UnityEngine::Transform* root);
void showCommunityCard();
void hideCommunityCard();
// When the opponents or the ghost changed.
void showCommunityRaceChange();
void clearCommunityNotice();
// Runs every frame while the card is shown.
void animateCommunityCard();

// The challenge, the playlists, the levels and a last row that tells how the search is going. The card lists what a
// challenge or playlist holds. Selects the first level if nothing is.
ListW<BSML::CustomCellInfo*> communityRows();
// Empty if what the card shows is not among the rows.
std::optional<int> selectedCommunityRow();
void selectCommunityRow(int row);
// Selects the level of a dare, downloads it and chooses the ghost to race.
void openSentDare(const SentDare& sent);

}
