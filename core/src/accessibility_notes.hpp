#pragma once

#include "autochart/accessibility.hpp"

#include <cstddef>
#include <vector>

// Where the notes of an adapted level lie.
namespace autochart {

// Notes this close together are cut at once.
constexpr double sameMomentSeconds = 0.02;

using PlacedNotes = std::vector<std::optional<AdaptedNote>>;

// Note indexes in the order of their times.
std::vector<std::size_t> notesInTimeOrder(const LevelObjects& level);

// The note a slider starts or ends at.
std::optional<std::size_t> noteAt(const LevelObjects& level, Hand hand, double seconds, const Note& note);

bool isInWall(const std::vector<PlayWall>& walls, double seconds, const Note& note);

// The nearest position that the hand reaches from the player's place.
Note withinReach(const Note& note, Hand hand, bool isSeated);

// How many rows each note's chain climbs; 0 for notes without one.
std::vector<int> chainRises(const LevelObjects& level);

// The position of a chain's head, low enough that a seated player reaches its end.
Note loweredForChain(Note note, int rise, bool isSeated);

// All notes for one hand, fewer of them and with cuts that alternate.
PlacedNotes oneHandedNotes(const LevelObjects& level, const std::vector<PlayWall>& walls, const AccessibleOptions& options,
                           Difficulty difficulty);

// Both hands' notes, moved within reach of a seated player.
PlacedNotes seatedNotes(const LevelObjects& level);

}
