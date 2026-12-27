#pragma once

#include <array>

namespace autochart {

using Triple = std::array<float, 3>;

// Three rows of four numbers: what a point's x, y, z and 1 are multiplied by. Groups may lie kilometres away and
// back again, which needs more digits than a float has.
using Affine = std::array<double, 12>;

inline constexpr Affine unmoved{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};

enum class Axis { X, Y, Z };

Affine moved(const Triple& distance);
Affine scaled(const Triple& factors);
Affine turned(Axis axis, double degrees);

// Scaled first, then turned around z, x and y, then moved.
Affine standing(const Triple& position, const Triple& rotation, const Triple& scale);

// The inner one is applied to a point first.
Affine operator*(const Affine& outer, const Affine& inner);

Triple applied(const Affine& matrix, const Triple& point);

// How long the sides of a unit cube become.
Triple sidesOf(const Affine& matrix);

bool isFinite(const Affine& matrix);

}
