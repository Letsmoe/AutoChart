#pragma once

#include "decoration/show_scene.hpp"

namespace autochart {

// Where an object of the stage is, in the game's own coordinates: z points away from the player.
struct StagePose {
    Triple position{};
    // x, y, z and w of a quaternion.
    std::array<float, 4> rotation{0, 0, 0, 1};
    Triple scale{1, 1, 1};

    bool operator==(const StagePose&) const = default;
};

// What a show makes of an object that rests in a pose. A group that stretches it askew leaves it at right angles,
// because the game knows nothing else.
StagePose movedPose(const StagePart& part, const StagePose& rest);

// What several elements make of the same object: of each field, what the last of them says that says something.
// which are indexes into parts, at least one.
StagePart mergedPart(std::span<const StagePart> parts, std::span<const std::size_t> which);

// Whether the show says where the object is, rather than only how it is turned or how large it is.
bool isMoved(const StagePart& part);
bool isTurned(const StagePart& part);
bool isResized(const StagePart& part);

}
