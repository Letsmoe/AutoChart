#include "decoration/saber_drawing.hpp"

#include <algorithm>
#include <cmath>
#include <map>

namespace autochart {
namespace {

constexpr std::size_t depthSteps = 2048;

// How much white is in parts that shine.
constexpr float whiteShare = 0.25f;

// In the saber's file, where +z is the upper side of a saber that points forward. The eye is behind and above.
constexpr Triple keyLight{0.36f, 0.27f, 0.89f};
constexpr Triple sideLight{-0.8f, -0.53f, -0.27f};
constexpr Triple keyReflection{0.24f, -0.19f, 0.95f};
constexpr float ambient = 0.34f;
constexpr float keyStrength = 0.72f;
constexpr float sideStrength = 0.3f;

float dot(const Triple& first, const Triple& second) {
    return first[0] * second[0] + first[1] * second[1] + first[2] * second[2];
}

float shadeOf(const SaberPart& part, const Triple& normal) {
    const float diffuse = keyStrength * std::max(0.0f, dot(normal, keyLight)) + sideStrength * std::max(0.0f, dot(normal, sideLight));
    // Metal shows its surroundings, which are dark, rather than its colour.
    return (ambient + diffuse) * (1 - 0.35f * part.metalness) + part.glow;
}

float shineOf(const SaberPart& part, const Triple& normal) {
    const float smoothness = 1 - part.roughness;
    const float sharpness = 4 + 60 * smoothness * smoothness;
    return (0.08f + 0.5f * part.metalness) * smoothness * std::pow(std::max(0.0f, dot(normal, keyReflection)), sharpness);
}

std::uint8_t byteOf(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
}

Triple shining(const Triple& color) {
    Triple result{};
    std::ranges::transform(color, result.begin(), [](float value) { return value + (1 - value) * whiteShare; });
    return result;
}

// Pictures repeat outside of 0 to 1, which one that holds several cannot do. Moves a triangle back into it.
float repeatOffset(float first, float second, float third) {
    return std::floor(std::min({first, second, third}) + 0.0001f);
}

}

SaberDrawing::SaberDrawing(const SaberMesh& mesh, const std::vector<TextureArea>& areas) {
    for (const SaberPart& part : mesh.parts) {
        addPart(mesh, part, areas.at(part.texture.value_or(mesh.textures.size())));
    }
}

void SaberDrawing::addPart(const SaberMesh& mesh, const SaberPart& part, const TextureArea& area) {
    for (std::size_t index = part.firstIndex; index < part.firstIndex + part.indexCount; index += 3) {
        addTriangle(mesh, part, area, index);
    }
}

// Corners are not shared: neighbours may need other places in the texture.
void SaberDrawing::addTriangle(const SaberMesh& mesh, const SaberPart& part, const TextureArea& area, std::size_t firstIndex) {
    const std::array<SaberCorner, 3> corners{mesh.corners[mesh.indices[firstIndex]], mesh.corners[mesh.indices[firstIndex + 1]],
                                             mesh.corners[mesh.indices[firstIndex + 2]]};
    const float left = repeatOffset(corners[0].texturePlace[0], corners[1].texturePlace[0], corners[2].texturePlace[0]);
    const float top = repeatOffset(corners[0].texturePlace[1], corners[1].texturePlace[1], corners[2].texturePlace[1]);
    Triple middle{};
    for (const SaberCorner& corner : corners) {
        const auto [x, y, z] = corner.position;
        cornerIndices.push_back(static_cast<std::int32_t>(cornerPositions.size()));
        cornerPositions.push_back({x, z, y});
        const float across = std::clamp(corner.texturePlace[0] - left, 0.0f, 1.0f);
        const float down = std::clamp(corner.texturePlace[1] - top, 0.0f, 1.0f);
        cornerTexturePlaces.push_back({area.x + across * area.width, area.y + (1 - down) * area.height});
        paints.push_back(
            {.role = part.role, .color = part.color, .shade = shadeOf(part, corner.normal), .shine = shineOf(part, corner.normal)});
        middle = {middle[0] + x / 3, middle[1] + z / 3, middle[2] + y / 3};
    }
    triangleMiddles.push_back(middle);
}

std::vector<Color8> SaberDrawing::colors(const Triple& own, const Triple& other) const {
    const Triple ownLight = shining(own);
    const Triple otherLight = shining(other);
    std::vector<Color8> colors;
    colors.reserve(paints.size());
    for (const Paint& paint : paints) {
        if (paint.role == SaberRole::Glow) {
            colors.push_back({byteOf(ownLight[0]), byteOf(ownLight[1]), byteOf(ownLight[2]), 255});
            continue;
        }
        if (paint.role == SaberRole::Other) {
            colors.push_back({byteOf(otherLight[0]), byteOf(otherLight[1]), byteOf(otherLight[2]), 255});
            continue;
        }
        Triple color = paint.color;
        if (paint.role == SaberRole::Lit) {
            color = own;
        }
        const auto lit = [&](float value) { return byteOf(value * paint.shade + paint.shine); };
        colors.push_back({lit(color[0]), lit(color[1]), lit(color[2]), 255});
    }
    return colors;
}

// Counts how many triangles are at each depth instead of comparing them, because this runs in every frame.
void SaberDrawing::sortTriangles(const Triple& eye, std::span<std::int32_t> sorted) {
    distances.resize(triangleMiddles.size());
    std::ranges::transform(triangleMiddles, distances.begin(),
                           [&](const Triple& middle) { return std::hypot(middle[0] - eye[0], middle[1] - eye[1], middle[2] - eye[2]); });
    if (distances.empty()) {
        return;
    }
    const auto [nearest, farthest] = std::ranges::minmax(distances);
    const float scale = (depthSteps - 1) / std::max(0.0001f, farthest - nearest);
    std::array<std::uint32_t, depthSteps + 1> starts{};
    triangleDepths.resize(distances.size());
    for (std::size_t triangle = 0; triangle < distances.size(); triangle++) {
        triangleDepths[triangle] = static_cast<std::uint16_t>((farthest - distances[triangle]) * scale);
        starts.at(triangleDepths[triangle] + 1U)++;
    }
    for (std::size_t step = 1; step < starts.size(); step++) {
        starts.at(step) += starts.at(step - 1);
    }
    for (std::size_t triangle = 0; triangle < distances.size(); triangle++) {
        const std::size_t place = starts.at(triangleDepths[triangle])++;
        std::copy_n(cornerIndices.begin() + static_cast<std::ptrdiff_t>(triangle * 3), 3,
                    sorted.begin() + static_cast<std::ptrdiff_t>(place * 3));
    }
}

}
