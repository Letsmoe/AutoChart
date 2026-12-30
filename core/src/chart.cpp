#include "autochart/chart.hpp"

namespace autochart {

std::string_view difficultyName(Difficulty difficulty) {
    constexpr std::array<std::string_view, 5> names{"Easy", "Normal", "Hard", "Expert", "ExpertPlus"};
    return names[static_cast<std::size_t>(difficulty)];
}

std::string_view difficultyLabel(Difficulty difficulty) {
    if (difficulty == Difficulty::ExpertPlus) {
        return "Expert+";
    }
    return difficultyName(difficulty);
}

}
