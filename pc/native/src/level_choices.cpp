#include "level_choices.hpp"

#include "autochart/density.hpp"
#include "autochart/errors.hpp"

#include <algorithm>

namespace autochart::pc {

Difficulty difficultyNamed(const std::string& name) {
    const auto found = std::ranges::find_if(allDifficulties, [&](Difficulty difficulty) { return difficultyName(difficulty) == name; });
    if (found == allDifficulties.end()) {
        throw UserError("There is no difficulty called " + name + ".");
    }
    return *found;
}

namespace {

std::optional<double> densityIn(const nlohmann::json& request) {
    const double density = request.value("density", 0.0);
    if (density <= 0) {
        return std::nullopt;
    }
    return std::clamp(density, minDensity, maxDensity);
}

}

LevelSettings levelSettings(const nlohmann::json& request) {
    return LevelSettings{
        .difficulty = difficultyNamed(request.at("difficulty").get<std::string>()),
        .instantsPerSecond = densityIn(request),
        .extras = switchesWithout(request.value("without", "")),
        .stage = stageNamed(request.value("stage", "")),
    };
}

}
