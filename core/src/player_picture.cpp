#include "autochart/player_picture.hpp"

#include <array>
#include <cstddef>

namespace autochart {
namespace {

constexpr char32_t unknownLetter = U'?';

// Dark enough for a white letter.
constexpr std::array<std::uint32_t, 8> circleColors{0xFFE0245E, 0xFF1476D4, 0xFF7A3FE0, 0xFF0E8A6A,
                                                    0xFFC2560C, 0xFFB01FA8, 0xFF3F51D9, 0xFF8A6A00};

// Zero for a byte that starts no letter.
std::size_t byteCount(unsigned char first) {
    if (first < 0x80) {
        return 1;
    }
    if (first >= 0xC2 && first < 0xE0) {
        return 2;
    }
    if (first >= 0xE0 && first < 0xF0) {
        return 3;
    }
    if (first >= 0xF0 && first < 0xF5) {
        return 4;
    }
    return 0;
}

char32_t firstLetter(const std::string& text) {
    if (text.empty()) {
        return unknownLetter;
    }
    const auto first = static_cast<unsigned char>(text.front());
    const std::size_t count = byteCount(first);
    if (count == 0 || count > text.size()) {
        return unknownLetter;
    }
    if (count == 1) {
        return first;
    }
    char32_t letter = first & (0x7F >> count);
    for (std::size_t index = 1; index < count; index++) {
        letter = (letter << 6) | (static_cast<unsigned char>(text[index]) & 0x3F);
    }
    return letter;
}

// Of the letters of western European languages; the others stay as they are.
char32_t upperCase(char32_t letter) {
    const bool isPlain = letter >= U'a' && letter <= U'z';
    const bool isAccented = letter >= 0xE0 && letter <= 0xFE && letter != 0xF7;
    if (isPlain || isAccented) {
        return letter - 0x20;
    }
    return letter;
}

// FNV-1a
std::uint32_t hashOf(const std::string& text) {
    std::uint32_t hash = 2166136261;
    for (const char letter : text) {
        hash = (hash ^ static_cast<unsigned char>(letter)) * 16777619;
    }
    return hash;
}

}

PlayerPicture playerPicture(const std::string& name, const std::string& playerId) {
    return {.letter = upperCase(firstLetter(name)), .color = circleColors.at(hashOf(playerId) % circleColors.size())};
}

}
