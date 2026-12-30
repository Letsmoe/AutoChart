#include "model/manifest.hpp"

#include "autochart/density.hpp"
#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace autochart {
namespace {

using Json = nlohmann::json;

AudioSpec audioSpec(const Json& audio) {
    return AudioSpec{
        .sampleRate = audio.at("sample_rate"),
        .hopLength = audio.at("hop_length"),
        .fftSize = audio.at("fft_size"),
        .framesPerSecond = audio.at("frames_per_second"),
        .melBands = audio.at("mel_bands"),
        .balanceBands = audio.at("balance_bands"),
        .silentMel = audio.at("silent_mel"),
    };
}

WindowSpec windowSpec(const Json& windows) {
    return WindowSpec{
        .windowFrames = windows.at("window_frames"),
        .marginFrames = windows.at("margin_frames"),
        .encoderStride = windows.at("encoder_stride"),
        .maxSequenceTokens = windows.at("max_sequence_tokens"),
    };
}

TokenSpec tokenSpec(const Json& tokens, int windowFrames) {
    return TokenSpec{
        .bos = tokens.at("bos"),
        .sep = tokens.at("sep"),
        .difficultyBase = tokens.at("difficulty_base"),
        .pastTimeBase = tokens.at("past_time_base"),
        .timeBase = tokens.at("time_base"),
        .leftNone = tokens.at("left_none"),
        .rightNone = tokens.at("right_none"),
        .windowFrames = windowFrames,
        .vocabularySize = tokens.at("vocabulary_size"),
    };
}

OnsetPeakSpec onsetPeakSpec(const Json& onsets) {
    return OnsetPeakSpec{
        .threshold = onsets.at("threshold"),
        .floor = onsets.at("floor"),
        .minGapFrames = onsets.at("min_gap_frames"),
        .minDensityShare = onsets.at("min_density_share"),
        .maxDensityShare = onsets.at("max_density_share"),
    };
}

ExtraSwitches extraKinds(const Json& names) {
    const auto holds = [&](const char* name) { return std::find(names.begin(), names.end(), name) != names.end(); };
    return ExtraSwitches{
        .arcs = holds("arcs"), .chains = holds("chains"), .bombs = holds("bombs"), .walls = holds("walls"), .lights = true};
}

std::array<DifficultySpec, 5> difficultySpecs(const Json& difficulties, const Json& playability) {
    std::array<DifficultySpec, 5> specs;
    for (Difficulty difficulty : allDifficulties) {
        const Json& entry = difficulties.at(std::string(difficultyName(difficulty)));
        specs[static_cast<std::size_t>(difficulty)] = DifficultySpec{
            .difficulty = difficulty,
            .instantsPerSecond = entry.at("density"),
            .minSpacingFrames = entry.at("min_spacing_frames"),
            .playability = {.resetFreeSeconds = playability.at("reset_free_seconds"),
                            .maxTurnDegrees = playability.at("max_turn_degrees"),
                            .maxCellsPerSecond = entry.at("max_hand_speed"),
                            .minSecondsBetweenCuts = entry.at("min_cut_gap_seconds"),
                            .maxCutsPerSecond = entry.at("max_cuts_per_second")},
            .extras = extraKinds(entry.at("extras")),
        };
    }
    return specs;
}

// Denser than ExpertPlus. Fitted on the few human charts that are, in the way of the manifest's limits.
struct FastLimits {
    double density;
    int minSpacingFrames;
    double maxCellsPerSecond;
    double minSecondsBetweenCuts;
    int maxCutsPerSecond;
};

constexpr std::array<FastLimits, 4> fastLimits{{
    {.density = 6.4, .minSpacingFrames = 7, .maxCellsPerSecond = 40, .minSecondsBetweenCuts = 0.12, .maxCutsPerSecond = 8},
    {.density = 8, .minSpacingFrames = 5, .maxCellsPerSecond = 45, .minSecondsBetweenCuts = 0.10, .maxCutsPerSecond = 10},
    {.density = 9.5, .minSpacingFrames = 5, .maxCellsPerSecond = 52, .minSecondsBetweenCuts = 0.09, .maxCutsPerSecond = 11},
    {.density = 11, .minSpacingFrames = 4, .maxCellsPerSecond = 55, .minSecondsBetweenCuts = 0.08, .maxCutsPerSecond = 12},
}};

std::vector<DifficultySpec> specsByDensity(const Manifest& manifest) {
    std::vector<DifficultySpec> specs(manifest.difficulties.begin(), manifest.difficulties.end());
    for (const FastLimits& limits : fastLimits) {
        DifficultySpec spec = manifest.difficulties.back();
        spec.instantsPerSecond = limits.density;
        spec.minSpacingFrames = limits.minSpacingFrames;
        spec.playability.maxCellsPerSecond = limits.maxCellsPerSecond;
        spec.playability.minSecondsBetweenCuts = limits.minSecondsBetweenCuts;
        spec.playability.maxCutsPerSecond = limits.maxCutsPerSecond;
        specs.push_back(spec);
    }
    return specs;
}

EventConstants eventConstants(const Json& events) {
    return EventConstants{
        .laserSpeeds = events.at("laser_speeds"),
        .wallSeconds = events.at("wall_seconds"),
        .maxArcFrames = events.at("max_arc_frames"),
        .bombMomentsPerMinute = events.at("moments_per_minute").at("bombs"),
        .wallMomentsPerMinute = events.at("moments_per_minute").at("walls"),
    };
}

EventSpec eventSpec(const Json& model) {
    EventSpec spec{
        .threshold = model.at("threshold"),
        .minGapFrames = model.at("min_gap_frames"),
        .temperature = model.at("temperature"),
        .stateWidth = model.at("state_width"),
        .slotChoices = {},
        .interactions = model.at("interactions"),
    };
    for (const Json& slot : model.at("slots")) {
        spec.slotChoices.push_back(slot.at("choices"));
    }
    return spec;
}

Manifest parseManifest(const Json& root) {
    const WindowSpec windows = windowSpec(root.at("windows"));
    return Manifest{
        .modelVersion = root.at("model_version"),
        .audio = audioSpec(root.at("audio")),
        .windows = windows,
        .tokens = tokenSpec(root.at("tokens"), windows.windowFrames),
        .onsetPeaks = onsetPeakSpec(root.at("onsets")),
        .leadInFrames = root.at("onsets").at("lead_in_frames"),
        .sampling = {.temperature = root.at("sampling").at("temperature"), .maxDotShare = root.at("sampling").at("max_dot_share")},
        .difficulties = difficultySpecs(root.at("difficulties"), root.at("playability")),
        .events = eventConstants(root.at("events")),
        .lights = eventSpec(root.at("lights")),
        .extras = eventSpec(root.at("extras")),
    };
}

}

DifficultySpec chartSpec(const Manifest& manifest, Difficulty difficulty, std::optional<double> density) {
    if (!density) {
        return manifest.difficulties[static_cast<std::size_t>(difficulty)];
    }
    const double wanted = std::clamp(*density, minDensity, maxDensity);
    const std::vector<DifficultySpec> specs = specsByDensity(manifest);
    const auto limitOf = [&](const auto& read) {
        std::vector<DensityPoint> points;
        for (const DifficultySpec& spec : specs) {
            points.push_back({.density = spec.instantsPerSecond, .value = static_cast<double>(read(spec))});
        }
        return valueAtDensity(points, wanted);
    };
    DifficultySpec spec = manifest.difficulties[static_cast<std::size_t>(nearestDifficulty(wanted))];
    spec.instantsPerSecond = wanted;
    spec.minSpacingFrames = std::lround(limitOf([](const DifficultySpec& known) { return known.minSpacingFrames; }));
    spec.playability.maxCellsPerSecond = limitOf([](const DifficultySpec& known) { return known.playability.maxCellsPerSecond; });
    spec.playability.minSecondsBetweenCuts = limitOf([](const DifficultySpec& known) { return known.playability.minSecondsBetweenCuts; });
    spec.playability.maxCutsPerSecond =
        std::lround(limitOf([](const DifficultySpec& known) { return known.playability.maxCutsPerSecond; }));
    return spec;
}

Manifest readManifest(const std::filesystem::path& manifestPath) {
    std::ifstream file(manifestPath);
    if (!file) {
        throw UserError("The model files are missing. Reinstall the mod. (No " + utf8Text(manifestPath) + ")");
    }
    try {
        return parseManifest(Json::parse(file));
    } catch (const Json::exception& failure) {
        throw UserError(std::string("The model manifest is damaged. Reinstall the mod. (") + failure.what() + ")");
    }
}

}
