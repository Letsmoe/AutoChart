#include "drawing_places.hpp"

#include <cmath>

namespace autochart {
namespace {

// Of unit length: where light comes from on plain surfaces.
constexpr Vector mainLight{0.303, 0.808, 0.505};
constexpr Vector sideLight{-0.702, 0.117, 0.702};
constexpr double ambientShare = 0.25;
constexpr double mainShare = 0.55;
constexpr double sideShare = 0.2;

Vector scaledTo(const Vector& vector, double length) {
    const double own = lengthOf(vector);
    if (own == 0) {
        return {0, 0, 0};
    }
    return {vector[0] * length / own, vector[1] * length / own, vector[2] * length / own};
}

Affine withAxes(const Affine& matrix, const Vector& right, const Vector& up, const Vector& back) {
    Affine turned = matrix;
    setColumn(turned, 0, right);
    setColumn(turned, 1, up);
    setColumn(turned, 2, back);
    return turned;
}

}

Vector cross(const Vector& first, const Vector& second) {
    return {first[1] * second[2] - first[2] * second[1], first[2] * second[0] - first[0] * second[2],
            first[0] * second[1] - first[1] * second[0]};
}

double dot(const Vector& first, const Vector& second) {
    return first[0] * second[0] + first[1] * second[1] + first[2] * second[2];
}

double lengthOf(const Vector& vector) {
    return std::sqrt(dot(vector, vector));
}

Vector columnOf(const Affine& matrix, std::size_t column) {
    return {matrix[column], matrix[4 + column], matrix[8 + column]};
}

void setColumn(Affine& matrix, std::size_t column, const Vector& vector) {
    matrix[column] = vector[0];
    matrix[4 + column] = vector[1];
    matrix[8 + column] = vector[2];
}

Vector fromEye(const Affine& matrix) {
    return {matrix[3] - playerEye[0], matrix[7] - playerEye[1], matrix[11] - playerEye[2]};
}

Affine turnedToPlayer(std::size_t kind, const Affine& matrix) {
    const Vector away = fromEye(matrix);
    const Vector toEye{-away[0], -away[1], -away[2]};
    const double width = lengthOf(columnOf(matrix, 0));
    if (kind == kindNamed("dot")) {
        const Vector right = cross({0, 1, 0}, toEye);
        const Vector up = cross(toEye, right);
        return withAxes(matrix, scaledTo(right, width), scaledTo(up, lengthOf(columnOf(matrix, 1))), scaledTo(toEye, 1));
    }
    if (kind == kindNamed("line")) {
        const Vector up = columnOf(matrix, 1);
        const Vector right = cross(up, toEye);
        return withAxes(matrix, scaledTo(right, width), up, scaledTo(cross(right, up), 1));
    }
    return matrix;
}

Affine widened(const Affine& matrix) {
    Affine result = matrix;
    for (std::size_t column = 0; column < 3; column++) {
        const Vector axis = columnOf(matrix, column);
        setColumn(result, column, scaledTo(axis, lengthOf(axis) + 2.0 * hazeWidth));
    }
    return result;
}

float shadeOf(const Vector& normal, const Vector& fromEye) {
    Vector facing = scaledTo(normal, 1);
    if (dot(facing, fromEye) > 0) {
        facing = {-facing[0], -facing[1], -facing[2]};
    }
    return static_cast<float>(ambientShare + mainShare * std::max(0.0, dot(facing, mainLight)) +
                              sideShare * std::max(0.0, dot(facing, sideLight)));
}

bool isLit(Look look) {
    return look == Look::Light || look == Look::Lamp;
}

Rgb whitened(const Rgb& rgb, float share) {
    const float white = brightestOf(rgb) * share;
    return {rgb[0] * (1 - share) + white, rgb[1] * (1 - share) + white, rgb[2] * (1 - share) + white};
}

float brightestOf(const Rgb& rgb) {
    return std::max({rgb[0], rgb[1], rgb[2]});
}

}
