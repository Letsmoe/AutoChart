#pragma once

#include "autochart/playlists.hpp"
#include "card_list.hpp"

#include "UnityEngine/Transform.hpp"

#include <functional>
#include <vector>

// The card of a playlist on the menu's community page. Main thread only.
namespace autochart {

// Pressing a level gives its number in the playlist, from 0 on.
void buildPlaylistCard(UnityEngine::Transform* root, const std::function<void(int)>& onLevelPressed);
// The rows are those of its levels.
void showPlaylistCard(const Playlist& playlist, const std::vector<CardRow>& rows);
void hidePlaylistCard();
// Runs every frame while the card is shown.
void animatePlaylistCard();

}
