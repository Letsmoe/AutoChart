#pragma once

#include "autochart/chart.hpp"
#include "autochart/extras.hpp"
#include "autochart/onset_selection.hpp"
#include "autochart/playability.hpp"
#include "autochart/tokens.hpp"
#include "model/event_sampler.hpp"
#include "model/note_sampler.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

struct AudioSpec {
    int sampleRate = 0;
    int hopLength = 0;
    int fftSize = 0;
    int framesPerSecond = 0;
    int melBands = 0;
    int balanceBands = 0;
    // The mel value of silence; its balance is 0.
    float silentMel = 0;
};

struct WindowSpec {
    int windowFrames = 0;
    // Frames the encoder hears before and after the window.
    int marginFrames = 0;
    // Input frames per position of the encoder's output.
    int encoderStride = 1;
    int maxSequenceTokens = 0;
};

struct DifficultySpec {
    // The one the model is told, which knows no others.
    Difficulty difficulty = Difficulty::Easy;
    double instantsPerSecond = 0;
    int minSpacingFrames = 0;
    PlayabilityLimits playability;
    // The kinds that suit the difficulty.
    ExtraSwitches extras;
};

// What the choices of the lights and extras models stand for.
struct EventConstants {
    std::vector<int> laserSpeeds;
    std::vector<double> wallSeconds;
    int maxArcFrames = 0;
    // How many moments between the notes a chart gets for each of the two.
    double bombMomentsPerMinute = 0;
    double wallMomentsPerMinute = 0;
};

// Every constant of the model, read from its manifest.json.
struct Manifest {
    std::string modelVersion;
    AudioSpec audio;
    WindowSpec windows;
    TokenSpec tokens;
    OnsetPeakSpec onsetPeaks;
    // No note comes earlier in the song.
    int leadInFrames = 0;
    SamplingSpec sampling;
    // Easy to ExpertPlus.
    std::array<DifficultySpec, 5> difficulties;
    EventConstants events;
    EventSpec lights;
    EventSpec extras;
};

// The difficulty's own, or one for the density, which may lie between and beyond those of the difficulties.
DifficultySpec chartSpec(const Manifest& manifest, Difficulty difficulty, std::optional<double> density);

Manifest readManifest(const std::filesystem::path& manifestPath);

}
