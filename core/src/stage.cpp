#include "autochart/stage.hpp"

#include <algorithm>
#include <cmath>

namespace autochart {
namespace {

// The middle and the usual spread of a trait, measured over 128 songs of human maps.
struct TraitScale {
    double middle;
    double spread;
};

constexpr TraitScale paceScale{4.3, 0.85};
constexpr TraitScale brightnessScale{-1.9, 0.55};
constexpr TraitScale contrastScale{3.2, 1.1};
constexpr double farthest = 2;

struct StageRecord {
    std::string_view name;
    std::string_view environment;
    // The music it suits, in spreads from the middle. A matter of taste, spread out so that every stage gets its songs.
    // Of no meaning for stages with group lights.
    SongCharacter suits;
};

// In the order of the Stage values.
constexpr std::array<StageRecord, allStages.size()> records{{
    {"The First", "DefaultEnvironment", {.pace = 0, .brightness = 0, .contrast = 0}},
    {"Origins", "OriginsEnvironment", {.pace = -1, .brightness = -0.8, .contrast = 0.2}},
    {"Triangle", "TriangleEnvironment", {.pace = -0.4, .brightness = 0.2, .contrast = -1}},
    {"Nice", "NiceEnvironment", {.pace = 0.8, .brightness = 0.5, .contrast = -0.9}},
    {"Big Mirror", "BigMirrorEnvironment", {.pace = 0.4, .brightness = 0.6, .contrast = 0.8}},
    {"Dragons", "DragonsEnvironment", {.pace = -0.5, .brightness = 0.2, .contrast = 1}},
    {"Panic", "PanicEnvironment", {.pace = 1.2, .brightness = 1, .contrast = 0.1}},
    {"Timbaland", "TimbalandEnvironment", {.pace = 0.4, .brightness = -1.1, .contrast = -0.2}},
    {"FitBeat", "FitBeatEnvironment", {.pace = 1.4, .brightness = -0.3, .contrast = 0}},
    {"BTS", "BTSEnvironment", {.pace = -0.4, .brightness = 1.1, .contrast = -0.2}},
    {"Billie", "BillieEnvironment", {.pace = -0.9, .brightness = -0.6, .contrast = 1.6}},
    {"Kaleidoscope", "KaleidoscopeEnvironment", {.pace = 0.8, .brightness = -0.4, .contrast = 1.5}},
    {"Dragons 2.0", "Dragons2Environment", {}},
}};

const StageRecord& recordOf(Stage stage) {
    return records[static_cast<std::size_t>(stage)];
}

double scaled(double value, const TraitScale& scale) {
    return std::clamp((value - scale.middle) / scale.spread, -farthest, farthest);
}

double squaredDistance(const SongCharacter& first, const SongCharacter& second) {
    return std::pow(first.pace - second.pace, 2) + std::pow(first.brightness - second.brightness, 2) +
           std::pow(first.contrast - second.contrast, 2);
}

}

std::string_view stageName(Stage stage) {
    return recordOf(stage).name;
}

std::optional<Stage> stageNamed(std::string_view name) {
    const auto found = std::find_if(allStages.begin(), allStages.end(), [&](Stage stage) { return stageName(stage) == name; });
    if (found == allStages.end()) {
        return std::nullopt;
    }
    return *found;
}

std::string environmentName(Stage stage) {
    return std::string(recordOf(stage).environment);
}

Stage fittingStage(const SongCharacter& song) {
    const SongCharacter relative{.pace = scaled(song.pace, paceScale),
                                 .brightness = scaled(song.brightness, brightnessScale),
                                 .contrast = scaled(song.contrast, contrastScale)};
    return *std::min_element(allStages.begin(), allStages.end(), [&](Stage first, Stage second) {
        if (hasGroupLights(first) != hasGroupLights(second)) {
            return hasGroupLights(second);
        }
        return squaredDistance(recordOf(first).suits, relative) < squaredDistance(recordOf(second).suits, relative);
    });
}

}
