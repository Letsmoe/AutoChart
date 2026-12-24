#include "autochart/tempo.hpp"

#include <cmath>

namespace autochart {

FixedTempoFitter::FixedTempoFitter(double beatsPerMinute) : beatsPerMinute(beatsPerMinute) {}

TimingFit FixedTempoFitter::fit(const std::vector<Instant>& instants, const std::vector<float>&, int framesPerSecond) const {
    TimingFit timing{.beatsPerMinute = beatsPerMinute, .instantBeats = {}};
    for (const Instant& instant : instants) {
        timing.instantBeats.push_back(static_cast<double>(instant.frame) / framesPerSecond * beatsPerMinute / 60);
    }
    return timing;
}

double snapToBeat(double timeSeconds, const BeatGrid& grid, double toleranceSeconds) {
    const double secondsPerBeat = 60 / grid.beatsPerMinute;
    const double beats = (timeSeconds - grid.firstBeatSeconds) / secondsPerBeat;
    double snapped = timeSeconds;
    double smallestError = toleranceSeconds;
    for (int division : {4, 3}) {
        const double candidate = grid.firstBeatSeconds + std::round(beats * division) / division * secondsPerBeat;
        if (std::abs(candidate - timeSeconds) <= smallestError) {
            snapped = candidate;
            smallestError = std::abs(candidate - timeSeconds);
        }
    }
    return snapped;
}

double refinePeakFrame(const std::vector<float>& probabilities, int frame) {
    if (frame <= 0 || frame + 1 >= static_cast<int>(probabilities.size())) {
        return frame;
    }
    const double before = probabilities[frame - 1];
    const double peak = probabilities[frame];
    const double after = probabilities[frame + 1];
    const double curvature = before - 2 * peak + after;
    if (curvature >= 0) {
        return frame;
    }
    return frame + 0.5 * (before - after) / curvature;
}

}
