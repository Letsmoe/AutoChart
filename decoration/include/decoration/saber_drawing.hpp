#pragma once

#include "decoration/corner_color.hpp"
#include "decoration/saber_file.hpp"

namespace autochart {

// Where a texture was put in the picture that holds all of them, from its bottom left corner.
struct TextureArea {
    float x = 0;
    float y = 0;
    float width = 1;
    float height = 1;
};

// A saber for a shader that knows neither light nor depth, which is all the mod can rely on: the light is
// painted onto the corners, and the triangles are sorted from back to front. Places are those of the game's
// saber: z points along the blade.
class SaberDrawing {
public:
    // One area for each texture; the last one is a white spot for parts without a texture.
    SaberDrawing(const SaberMesh& mesh, const std::vector<TextureArea>& areas);

    // Red, green and blue from 0 to 1.
    std::vector<Color8> colors(const Triple& own, const Triple& other) const;

    const std::vector<Triple>& positions() const {
        return cornerPositions;
    }
    // From the picture's bottom left corner.
    const std::vector<std::array<float, 2>>& texturePlaces() const {
        return cornerTexturePlaces;
    }
    std::size_t indexCount() const {
        return cornerIndices.size();
    }
    // Writes indexCount() indices, the triangles far from the eye first. The eye is in the saber's own space.
    void sortTriangles(const Triple& eye, std::span<std::int32_t> sorted);

private:
    // How a corner is painted, apart from the colour.
    struct Paint {
        SaberRole role;
        Triple color;
        float shade;
        // White reflections.
        float shine;
    };

    void addPart(const SaberMesh& mesh, const SaberPart& part, const TextureArea& area);
    void addTriangle(const SaberMesh& mesh, const SaberPart& part, const TextureArea& area, std::size_t firstIndex);

    std::vector<Triple> cornerPositions;
    std::vector<std::array<float, 2>> cornerTexturePlaces;
    std::vector<Paint> paints;
    std::vector<std::int32_t> cornerIndices;
    std::vector<Triple> triangleMiddles;
    // Kept between calls to spare the allocations.
    std::vector<float> distances;
    std::vector<std::uint16_t> triangleDepths;
};

}
