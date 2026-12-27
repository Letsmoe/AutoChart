#include "autochart/generation_text.hpp"

#include <array>
#include <cstdio>

namespace autochart {

std::string secondsText(double seconds) {
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), "%.1f s", seconds);
    return text.data();
}

std::string readyText(const GenerationSummary& summary) {
    std::string notes = " notes";
    if (summary.noteCount == 1) {
        notes = " note";
    }
    return "Ready in " + secondsText(summary.seconds) + ", " + std::to_string(summary.noteCount) + notes;
}

}
