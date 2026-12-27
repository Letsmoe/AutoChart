#pragma once

#include "decoration/element_light.hpp"
#include "decoration/element_shapes.hpp"

// What painted corners and instances have in common.
namespace autochart {

// Where the player's eyes are, about. In the site's coordinates.
inline constexpr std::array<double, 3> playerEye{0, 1.7, 0};

// Halos stand for the glow the game's own lights get from its shaders.
inline constexpr float hazeWidth = 0.075f;
inline constexpr float hazeStrength = 0.17f;

using Vector = std::array<double, 3>;

Vector cross(const Vector& first, const Vector& second);
double dot(const Vector& first, const Vector& second);
double lengthOf(const Vector& vector);

// One of the axes of a matrix, or its middle as the last column.
Vector columnOf(const Affine& matrix, std::size_t column);
void setColumn(Affine& matrix, std::size_t column, const Vector& vector);

Vector fromEye(const Affine& matrix);

// A dot is turned to the player, a line around itself. Everything else stays as it is.
Affine turnedToPlayer(std::size_t kind, const Affine& matrix);

// The place of the haze around something.
Affine widened(const Affine& matrix);

// The brightness of a plain surface from 0 to 1. The normal may have any length and either direction.
float shadeOf(const Vector& normal, const Vector& fromEye);

bool isLit(Look look);

// The colour with a little white in it, as very bright light looks.
Rgb whitened(const Rgb& rgb, float share);

float brightestOf(const Rgb& rgb);

}
