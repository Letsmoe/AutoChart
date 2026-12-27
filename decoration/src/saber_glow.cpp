#include "decoration/saber_glow.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace autochart {
namespace {

Triple inGame(const Triple& inFile) {
    return {inFile[0], inFile[2], inFile[1]};
}

Triple difference(const Triple& first, const Triple& second) {
    return {first[0] - second[0], first[1] - second[1], first[2] - second[2]};
}

// Whether the corners go round the way the game wants for a surface with this normal.
bool isFrontOutside(const std::array<Triple, 3>& places, const Triple& normal) {
    const Triple one = difference(places[1], places[0]);
    const Triple two = difference(places[2], places[0]);
    const Triple facing{one[1] * two[2] - one[2] * two[1], one[2] * two[0] - one[0] * two[2], one[0] * two[1] - one[1] * two[0]};
    return facing[0] * normal[0] + facing[1] * normal[1] + facing[2] * normal[2] >= 0;
}

void addTriangle(GlowShape& shape, const SaberMesh& mesh, std::size_t firstIndex) {
    std::array<Triple, 3> places{};
    std::array<Triple, 3> normals{};
    for (std::size_t corner = 0; corner < 3; corner++) {
        const SaberCorner& source = mesh.corners[mesh.indices[firstIndex + corner]];
        places.at(corner) = inGame(source.position);
        normals.at(corner) = inGame(source.normal);
    }
    if (!isFrontOutside(places, normals[0])) {
        std::swap(places[1], places[2]);
        std::swap(normals[1], normals[2]);
    }
    shape.positions.insert(shape.positions.end(), places.begin(), places.end());
    shape.normals.insert(shape.normals.end(), normals.begin(), normals.end());
}

}

GlowShape glowShape(const SaberMesh& mesh, SaberRole role) {
    GlowShape shape;
    for (const SaberPart& part : mesh.parts) {
        if (part.role != role) {
            continue;
        }
        for (std::size_t index = part.firstIndex; index < part.firstIndex + part.indexCount; index += 3) {
            addTriangle(shape, mesh, index);
        }
    }
    return shape;
}

SaberMesh withoutGlow(SaberMesh mesh) {
    std::erase_if(mesh.parts, [](const SaberPart& part) { return part.role == SaberRole::Glow || part.role == SaberRole::Other; });
    return mesh;
}

}
