#pragma once

#include <optional>
#include <span>
#include <vector>

namespace autochart {

struct OnsetPeak {
    // From the window start.
    int frame = 0;
    float probability = 0;
};

struct OnsetPeakSpec {
    // Peaks below this are only taken while a window holds fewer instants than minDensityShare asks for.
    float threshold = 0;
    // No peak below this becomes an instant.
    float floor = 0;
    int minGapFrames = 0;
    // Of the difficulty's instants per second.
    double minDensityShare = 0;
    double maxDensityShare = 0;
};

struct OnsetWindow {
    // Probabilities before the window in the encoder input.
    int marginFrames = 0;
    int windowFrames = 0;
};

// Peaks inside the window at the floor or above; of peaks closer than the minimum gap the strongest is kept.
std::vector<OnsetPeak> onsetPeaks(std::span<const float> probabilities, const OnsetWindow& window, const OnsetPeakSpec& spec);

// The frames of the `count` strongest peaks, in time order.
std::vector<int> strongestFrames(std::vector<OnsetPeak> peaks, std::size_t count);

// Frames count from the window start.
struct InstantSelection {
    double instantsPerSecond = 0;
    int minSpacingFrames = 0;
    // The part of the window that may hold notes.
    int firstFrame = 0;
    int endFrame = 0;
    // The last instant before the window.
    std::optional<int> previousFrame;
    int framesPerSecond = 0;
};

// When the window's notes come, strongest peaks first, limited by the difficulty's density and spacing.
std::vector<int> selectInstantFrames(const std::vector<OnsetPeak>& peaks, const InstantSelection& selection, const OnsetPeakSpec& spec);

}
