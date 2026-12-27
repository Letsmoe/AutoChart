#pragma once

#include "decoration/affine.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace autochart {

// What a part of a saber is painted in: its own colour, the saber's colour like paint or like light, or the
// colour of the other hand like light.
enum class SaberRole : std::uint8_t { Own, Lit, Glow, Other };

struct SaberPart {
    SaberRole role = SaberRole::Own;
    // Index into the textures.
    std::optional<std::size_t> texture;
    // From 0 to 1.
    Triple color{};
    float metalness = 0;
    float roughness = 0;
    float glow = 0;
    std::size_t firstIndex = 0;
    std::size_t indexCount = 0;
};

struct SaberCorner {
    Triple position;
    Triple normal;
    // From the picture's top left corner.
    std::array<float, 2> texturePlace;
};

// In metres. The hand holds the origin and the blade points along +y.
struct SaberMesh {
    std::vector<SaberCorner> corners;
    std::vector<std::uint16_t> indices;
    std::vector<SaberPart> parts;
    // PNG files.
    std::vector<std::vector<unsigned char>> textures;
};

inline constexpr std::size_t maxSaberBytes = 16'000'000;

// Reads the site's format, see its docs/sabers.md. Throws UserError for anything else.
SaberMesh readSaber(std::span<const unsigned char> file);

}
