#include "autochart/density.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace autochart {

double usualDensity(Difficulty difficulty) {
    constexpr std::array<double, 5> densities{1.45, 2.11, 2.82, 3.48, 4.16};
    return densities[static_cast<std::size_t>(difficulty)];
}

Difficulty nearestDifficulty(double density) {
    return *std::ranges::min_element(allDifficulties, {},
                                     [&](Difficulty difficulty) { return std::abs(usualDensity(difficulty) - density); });
}

double nearestStep(double density, double step) {
    return std::round(density / step) * step;
}

std::optional<Difficulty> difficultyAtStep(double density, double step) {
    const Difficulty nearest = nearestDifficulty(density);
    if (std::abs(nearestStep(usualDensity(nearest), step) - density) > step / 2) {
        return std::nullopt;
    }
    return nearest;
}

std::string densityText(double density) {
    return std::format("{:.1f}/s", density);
}

double valueAtDensity(std::span<const DensityPoint> points, double density) {
    const auto above = std::ranges::find_if(points, [&](const DensityPoint& point) { return point.density >= density; });
    if (above == points.begin()) {
        return points.front().value;
    }
    if (above == points.end()) {
        return points.back().value;
    }
    const DensityPoint& below = *std::prev(above);
    const double share = (density - below.density) / (above->density - below.density);
    return below.value + share * (above->value - below.value);
}

double densityStepOf(const LevelSettings& settings) {
    return settings.instantsPerSecond.value_or(nearestStep(usualDensity(settings.difficulty), densityStep));
}

LevelSettings settingsAtStep(LevelSettings settings, double density) {
    settings.difficulty = nearestDifficulty(density);
    settings.instantsPerSecond.reset();
    if (!difficultyAtStep(density, densityStep)) {
        settings.instantsPerSecond = density;
    }
    return settings;
}

std::map<Difficulty, double> sameDensity(const std::vector<Difficulty>& difficulties, std::optional<double> density) {
    std::map<Difficulty, double> densities;
    if (!density) {
        return densities;
    }
    for (const Difficulty difficulty : difficulties) {
        densities.emplace(difficulty, *density);
    }
    return densities;
}

}
