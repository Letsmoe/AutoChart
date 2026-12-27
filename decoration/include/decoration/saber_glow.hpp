#pragma once

#include "decoration/saber_file.hpp"

namespace autochart {

// Parts of a saber for a material of the game that shines in one colour. Places are those of the game's saber:
// z points along the blade. Each three corners are a triangle, whose front is where the game expects it.
struct GlowShape {
    std::vector<Triple> positions;
    std::vector<Triple> normals;
};

// Of all parts with this role; empty if there are none.
GlowShape glowShape(const SaberMesh& mesh, SaberRole role);

// What is left to paint when the shining parts are shown by the game's material.
SaberMesh withoutGlow(SaberMesh mesh);

}
