#include "decoration/stage_pose.hpp"

#include "drawing_places.hpp"

#include <cmath>
#include <numbers>

namespace autochart {
namespace {

using Quaternion = std::array<float, 4>;

constexpr double leastLength = 1e-9;

// Around z first, then x, then y. The angles are the site's.
Quaternion quaternionOf(const Triple& degrees) {
    constexpr float halfDegree = std::numbers::pi_v<float> / 360;
    const float x = -degrees[0] * halfDegree;
    const float y = -degrees[1] * halfDegree;
    const float z = degrees[2] * halfDegree;
    const float sinX = std::sin(x);
    const float sinY = std::sin(y);
    const float sinZ = std::sin(z);
    const float cosX = std::cos(x);
    const float cosY = std::cos(y);
    const float cosZ = std::cos(z);
    return {cosY * sinX * cosZ + sinY * cosX * sinZ, sinY * cosX * cosZ - cosY * sinX * sinZ, cosY * cosX * sinZ - sinY * sinX * cosZ,
            cosY * cosX * cosZ + sinY * sinX * sinZ};
}

Vector turnedBy(const Quaternion& rotation, const Vector& vector) {
    const Vector axis{rotation[0], rotation[1], rotation[2]};
    const Vector side = cross(axis, vector);
    const Vector further = cross(axis, side);
    Vector result{};
    for (std::size_t index = 0; index < 3; index++) {
        result.at(index) = vector.at(index) + 2 * (rotation[3] * side.at(index) + further.at(index));
    }
    return result;
}

Affine matrixOf(const StagePose& pose) {
    Affine matrix = unmoved;
    for (std::size_t axis = 0; axis < 3; axis++) {
        Vector direction{};
        direction.at(axis) = pose.scale.at(axis);
        setColumn(matrix, axis, turnedBy(pose.rotation, direction));
        matrix.at(axis * 4 + 3) = pose.position.at(axis);
    }
    return matrix;
}

// The same movement with z pointing the other way.
Affine inGame(const Affine& matrix) {
    Affine mirrored = matrix;
    for (const std::size_t place : {2U, 6U, 8U, 9U, 11U}) {
        mirrored.at(place) = -mirrored.at(place);
    }
    return mirrored;
}

Vector withoutPart(const Vector& vector, const Vector& direction) {
    const double part = dot(vector, direction);
    return {vector[0] - direction[0] * part, vector[1] - direction[1] * part, vector[2] - direction[2] * part};
}

Vector divided(const Vector& vector, double divisor) {
    return {vector[0] / divisor, vector[1] / divisor, vector[2] / divisor};
}

// Of three directions at right angles to each other.
Quaternion quaternionOf(const Vector& right, const Vector& up, const Vector& forward) {
    const double trace = right[0] + up[1] + forward[2];
    const std::array<double, 4> sums{1 + right[0] - up[1] - forward[2], 1 - right[0] + up[1] - forward[2],
                                     1 - right[0] - up[1] + forward[2], 1 + trace};
    std::array<double, 4> parts{};
    const auto largest = static_cast<std::size_t>(std::ranges::max_element(sums) - sums.begin());
    switch (largest) {
        case 0:
            parts = {sums[0], up[0] + right[1], forward[0] + right[2], up[2] - forward[1]};
            break;
        case 1:
            parts = {up[0] + right[1], sums[1], forward[1] + up[2], forward[0] - right[2]};
            break;
        case 2:
            parts = {forward[0] + right[2], forward[1] + up[2], sums[2], right[1] - up[0]};
            break;
        default:
            parts = {up[2] - forward[1], forward[0] - right[2], right[1] - up[0], sums[3]};
            break;
    }
    const double length = 2 * std::sqrt(sums.at(largest));
    return {static_cast<float>(parts[0] / length), static_cast<float>(parts[1] / length), static_cast<float>(parts[2] / length),
            static_cast<float>(parts[3] / length)};
}

// Leaves the rotation as it is if the matrix has no size in some direction, because then it says none.
StagePose poseOf(const Affine& matrix, const StagePose& before) {
    StagePose pose = before;
    std::array<double, 3> lengths{};
    for (std::size_t axis = 0; axis < 3; axis++) {
        pose.position.at(axis) = static_cast<float>(matrix.at(axis * 4 + 3));
        lengths.at(axis) = lengthOf(columnOf(matrix, axis));
        pose.scale.at(axis) = static_cast<float>(lengths.at(axis));
    }
    if (std::ranges::min(lengths) < leastLength) {
        return pose;
    }
    Vector right = divided(columnOf(matrix, 0), lengths[0]);
    const Vector upwards = withoutPart(columnOf(matrix, 1), right);
    const double height = lengthOf(upwards);
    if (height < leastLength) {
        return pose;
    }
    const Vector up = divided(upwards, height);
    // A mirrored object is turned as if it was not, and has a negative width.
    if (dot(cross(right, up), columnOf(matrix, 2)) < 0) {
        right = {-right[0], -right[1], -right[2]};
        pose.scale[0] = -pose.scale[0];
    }
    pose.rotation = quaternionOf(right, up, cross(right, up));
    return pose;
}

template <typename Value>
void takeIfGiven(std::optional<Value>& value, const std::optional<Value>& later) {
    if (later) {
        value = later;
    }
}

}

bool isMoved(const StagePart& part) {
    return part.position.has_value() || part.around != unmoved;
}

bool isTurned(const StagePart& part) {
    return part.rotation.has_value() || part.around != unmoved;
}

bool isResized(const StagePart& part) {
    return part.scale.has_value() || part.around != unmoved;
}

StagePose movedPose(const StagePart& part, const StagePose& rest) {
    StagePose pose = rest;
    if (part.position) {
        pose.position = {(*part.position)[0], (*part.position)[1], -(*part.position)[2]};
    }
    if (part.rotation) {
        pose.rotation = quaternionOf(*part.rotation);
    }
    if (part.scale) {
        pose.scale = *part.scale;
    }
    if (part.around == unmoved) {
        return pose;
    }
    return poseOf(inGame(part.around) * matrixOf(pose), pose);
}

StagePart mergedPart(std::span<const StagePart> parts, std::span<const std::size_t> which) {
    StagePart merged = parts[which.front()];
    for (const std::size_t index : which.subspan(1)) {
        const StagePart& later = parts[index];
        takeIfGiven(merged.position, later.position);
        takeIfGiven(merged.rotation, later.rotation);
        takeIfGiven(merged.scale, later.scale);
        takeIfGiven(merged.brightness, later.brightness);
        takeIfGiven(merged.glow, later.glow);
        takeIfGiven(merged.color, later.color);
        if (later.around != unmoved) {
            merged.around = later.around;
        }
    }
    return merged;
}

}
