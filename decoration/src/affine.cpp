#include "decoration/affine.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace autochart {
namespace {

struct Turn {
    explicit Turn(double degrees) : cos(std::cos(degrees * std::numbers::pi / 180)), sin(std::sin(degrees * std::numbers::pi / 180)) {}

    double cos;
    double sin;
};

}

Affine moved(const Triple& distance) {
    return {1, 0, 0, distance[0], 0, 1, 0, distance[1], 0, 0, 1, distance[2]};
}

Affine scaled(const Triple& factors) {
    return {factors[0], 0, 0, 0, 0, factors[1], 0, 0, 0, 0, factors[2], 0};
}

Affine turned(Axis axis, double degrees) {
    const auto [cos, sin] = Turn(degrees);
    switch (axis) {
        case Axis::X:
            return {1, 0, 0, 0, 0, cos, -sin, 0, 0, sin, cos, 0};
        case Axis::Y:
            return {cos, 0, sin, 0, 0, 1, 0, 0, -sin, 0, cos, 0};
        case Axis::Z:
            return {cos, -sin, 0, 0, sin, cos, 0, 0, 0, 0, 1, 0};
    }
    return unmoved;
}

Affine standing(const Triple& position, const Triple& rotation, const Triple& scale) {
    const Turn x(rotation[0]);
    const Turn y(rotation[1]);
    const Turn z(rotation[2]);
    return {
        (y.cos * z.cos + y.sin * x.sin * z.sin) * scale[0],
        (y.sin * x.sin * z.cos - y.cos * z.sin) * scale[1],
        y.sin * x.cos * scale[2],
        position[0],
        x.cos * z.sin * scale[0],
        x.cos * z.cos * scale[1],
        -x.sin * scale[2],
        position[1],
        (y.cos * x.sin * z.sin - y.sin * z.cos) * scale[0],
        (y.sin * z.sin + y.cos * x.sin * z.cos) * scale[1],
        y.cos * x.cos * scale[2],
        position[2],
    };
}

Affine operator*(const Affine& outer, const Affine& inner) {
    Affine result;
    for (std::size_t row = 0; row < 12; row += 4) {
        const double x = outer[row];
        const double y = outer[row + 1];
        const double z = outer[row + 2];
        for (std::size_t column = 0; column < 4; column++) {
            result[row + column] = x * inner[column] + y * inner[4 + column] + z * inner[8 + column];
        }
        result[row + 3] += outer[row + 3];
    }
    return result;
}

Triple applied(const Affine& matrix, const Triple& point) {
    Triple result;
    for (std::size_t axis = 0; axis < 3; axis++) {
        const double* row = matrix.data() + axis * 4;
        result[axis] = static_cast<float>(row[0] * point[0] + row[1] * point[1] + row[2] * point[2] + row[3]);
    }
    return result;
}

Triple sidesOf(const Affine& matrix) {
    Triple sides;
    for (std::size_t axis = 0; axis < 3; axis++) {
        const double squares = matrix[axis] * matrix[axis] + matrix[4 + axis] * matrix[4 + axis] + matrix[8 + axis] * matrix[8 + axis];
        sides[axis] = static_cast<float>(std::sqrt(squares));
    }
    return sides;
}

bool isFinite(const Affine& matrix) {
    return std::ranges::all_of(matrix, [](double number) { return std::isfinite(number); });
}

}
