#pragma once

#include "decoration/light_elements.hpp"

#include <cstdint>
#include <span>

namespace autochart {

struct ShapeCorner {
    Triple position{};
    std::array<std::int8_t, 3> normal{};
    // How far along the shape the corner is; 256 would be the end, which is the same as the start.
    std::uint8_t phase = 0;
    // How much of each channel it shows.
    std::array<std::uint8_t, 3> paint{};
    std::uint8_t unused = 0;
};

// Front sides go around counterclockwise, seen in the site's coordinates.
struct ShapePart {
    std::vector<ShapeCorner> corners;
    // Three to a triangle.
    std::vector<std::uint16_t> indices;
};

struct ElementShape {
    // Takes the light of the channels.
    ShapePart glow;
    // The white middle of the lines.
    ShapePart core;
    // Dark metal and glass.
    ShapePart body;
};

// How many corners round pieces have.
enum class MeshDetail : std::uint8_t { Fine, Coarse };

// Reads the format that tools/decoration/export.ts of the site writes: the pieces and the ready-made shapes, in the
// order of elementKinds. Throws UserError.
std::vector<ElementShape> readShapes(std::span<const unsigned char> file);

// What corners with colours of their own show of a kind the mod has the shape of. Only pieces have a coarse form.
// A dot and a line fade towards their edges, and have to be turned to the player.
const ElementShape& shapeOf(std::size_t kind, MeshDetail detail = MeshDetail::Fine);

// A piece for a single colour. Flat ones have two sides.
const ShapePart& plainPiece(std::size_t kind, MeshDetail detail = MeshDetail::Fine);

// How much light a kind gives compared to a piece of the same scale, for the flash limit.
float lightSize(std::size_t kind);

}
