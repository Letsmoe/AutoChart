#pragma once

#include <cstddef>
#include <string>

namespace autochart {

// How long a level took to make, from the player's request until it can be played.
struct GenerationSummary {
    double seconds = 0;
    std::size_t noteCount = 0;
};

// With one decimal, such as "5.2 s".
std::string secondsText(double seconds);
std::string readyText(const GenerationSummary& summary);

}
