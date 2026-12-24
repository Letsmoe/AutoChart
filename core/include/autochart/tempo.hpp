#pragma once

#include "autochart/chart.hpp"

#include <vector>

namespace autochart {

struct TimingFit {
    double beatsPerMinute = 120;
    // One entry per instant, in beats of the fitted tempo.
    std::vector<double> instantBeats;
};

class TempoFitter {
public:
    virtual ~TempoFitter() = default;
    virtual TimingFit fit(const std::vector<Instant>& instants, const std::vector<float>& beatProbabilities, int framesPerSecond) const = 0;
};

// Keeps every note at its time and writes it at a fixed tempo.
class FixedTempoFitter : public TempoFitter {
public:
    explicit FixedTempoFitter(double beatsPerMinute = 120);

    TimingFit fit(const std::vector<Instant>& instants, const std::vector<float>& beatProbabilities, int framesPerSecond) const override;

private:
    double beatsPerMinute;
};

struct BeatGrid {
    double beatsPerMinute = 120;
    double firstBeatSeconds = 0;
};

// Moves a time to the nearest 1/4 or 1/3 beat when that is within the tolerance.
double snapToBeat(double timeSeconds, const BeatGrid& grid, double toleranceSeconds = 0.025);

// The peak's position to a fraction of a frame, from a parabola through it and its neighbours.
double refinePeakFrame(const std::vector<float>& probabilities, int frame);

}
