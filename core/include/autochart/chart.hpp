#pragma once

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace autochart {

enum class Difficulty { Easy, Normal, Hard, Expert, ExpertPlus };

inline constexpr std::array<Difficulty, 5> allDifficulties{Difficulty::Easy, Difficulty::Normal, Difficulty::Hard, Difficulty::Expert,
                                                           Difficulty::ExpertPlus};

std::string_view difficultyName(Difficulty difficulty);
// As the game writes it, such as "Expert+".
std::string_view difficultyLabel(Difficulty difficulty);

enum class Hand { Left, Right };

// The game's cut direction numbering.
enum CutDirection { Up, Down, Left, Right, UpLeft, UpRight, DownLeft, DownRight, Any };

inline constexpr int columnCount = 4;
inline constexpr int rowCount = 3;
inline constexpr int directionCount = 9;

struct Note {
    int column = 0;
    int row = 0;
    int direction = Any;

    bool operator==(const Note&) const = default;
};

struct Instant {
    // 10 ms steps from the start of the song.
    int frame = 0;
    std::optional<Note> left;
    std::optional<Note> right;

    bool operator==(const Instant&) const = default;
};

}
