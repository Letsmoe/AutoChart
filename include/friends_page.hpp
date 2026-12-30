#pragma once

#include "bsml/shared/BSML.hpp"

#include "UnityEngine/Transform.hpp"

#include <optional>
#include <string>

// The menu's page with the player's friends. Main thread only.
namespace autochart {

void buildFriendsCard(UnityEngine::Transform* root);
void showFriendsCard();
// Also gives up what waited for the page: a level to start after its download.
void hideFriendsCard();
void clearFriendsNotice();
// When the opponents or the ghost changed.
void showFriendsRaceChange();
// Runs every frame while the card is shown.
void animateFriendsCard();

// Asks the site for the friends if needed, and for players of this name.
void searchFriends(const std::string& name);
// Requests and friends, or the players found; and a row about what is going on. The card lists a friend's levels.
ListW<BSML::CustomCellInfo*> friendRows();
// Empty if the selected one is not among the rows.
std::optional<int> selectedFriendRow();
void selectFriendRow(int row);

}
