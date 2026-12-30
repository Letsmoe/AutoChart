#pragma once

#include "autochart/chart.hpp"
#include "autochart/song_library.hpp"

#include <map>
#include <optional>
#include <span>
#include <string>
#include <vector>

// How many instants with notes a chart is asked to have per second.
namespace autochart {

inline constexpr double minDensity = 1;
inline constexpr double maxDensity = 11;
// Coarse enough to aim at on a slider, and every difficulty has a step of its own.
inline constexpr double densityStep = 0.5;

// What the model's manifest has for the difficulty.
double usualDensity(Difficulty difficulty);
Difficulty nearestDifficulty(double density);

// The difficulty whose usual density is closest to this one among the multiples of `step`.
std::optional<Difficulty> difficultyAtStep(double density, double step);
double nearestStep(double density, double step);

// Such as "4.5/s".
std::string densityText(double density);

struct DensityPoint {
    double density = 0;
    double value = 0;
};

// Linear between the points, which are in order of density, and level outside of them.
double valueAtDensity(std::span<const DensityPoint> points, double density);

// The step that stands for the settings.
double densityStepOf(const LevelSettings& settings);
// Of a step. At a difficulty's own one they are the same as without a density.
LevelSettings settingsAtStep(LevelSettings settings, double density);

// The same density for all of these; none if it is missing.
std::map<Difficulty, double> sameDensity(const std::vector<Difficulty>& difficulties, std::optional<double> density);

}
