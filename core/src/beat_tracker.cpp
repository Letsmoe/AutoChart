#include "autochart/beat_tracker.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace autochart {
namespace {

constexpr double slowestBeatSeconds = 0.9;
constexpr double fastestBeatSeconds = 0.32;
constexpr double usualBeatSeconds = 0.5;
// In octaves around the usual spacing.
constexpr double usualSpread = 0.7;
// How strongly beats keep their spacing against what the model hears.
constexpr double steadiness = 25;

// How well the song repeats after so many frames.
double repetition(const std::vector<float>& probabilities, int spacing) {
    double sum = 0;
    for (std::size_t frame = spacing; frame < probabilities.size(); frame++) {
        const double before = std::max({probabilities[frame - spacing], probabilities[frame - spacing + 1],
                                        probabilities[std::max<std::size_t>(frame, spacing + 1) - spacing - 1]});
        sum += probabilities[frame] * before;
    }
    return sum / static_cast<double>(probabilities.size() - spacing);
}

int beatSpacing(const std::vector<float>& probabilities, int framesPerSecond) {
    int best = static_cast<int>(usualBeatSeconds * framesPerSecond);
    double highest = 0;
    const int longest = std::min<int>(slowestBeatSeconds * framesPerSecond, static_cast<int>(probabilities.size()) / 2);
    for (int spacing = static_cast<int>(fastestBeatSeconds * framesPerSecond); spacing <= longest; spacing++) {
        const double octaves = std::log2(spacing / (usualBeatSeconds * framesPerSecond));
        const double score = repetition(probabilities, spacing) * std::exp(-0.5 * std::pow(octaves / usualSpread, 2));
        if (score > highest) {
            highest = score;
            best = spacing;
        }
    }
    return best;
}

struct Trail {
    std::vector<double> scores;
    // The beat before, or -1.
    std::vector<int> previous;
};

// Continues the best chain of beats that ends early enough before the frame.
void extendTrail(Trail& trail, int frame, int spacing, double probability) {
    double best = 0;
    for (int before = std::max(0, frame - 2 * spacing); before <= frame - spacing / 2; before++) {
        const double strain = std::log2(static_cast<double>(frame - before) / spacing);
        const double score = trail.scores[before] - steadiness * strain * strain;
        if (trail.previous[frame] == -1 || score > best) {
            best = score;
            trail.previous[frame] = before;
        }
    }
    trail.scores[frame] = probability + best;
}

// The best chain of beats that ends at each frame.
Trail bestChains(const std::vector<float>& probabilities, int spacing) {
    const int frameCount = static_cast<int>(probabilities.size());
    Trail trail{.scores = std::vector<double>(frameCount), .previous = std::vector<int>(frameCount, -1)};
    for (int frame = 0; frame < frameCount; frame++) {
        extendTrail(trail, frame, spacing, probabilities[frame]);
    }
    return trail;
}

}

std::vector<int> trackBeats(const std::vector<float>& probabilities, int framesPerSecond) {
    if (probabilities.empty()) {
        return {};
    }
    const int spacing = beatSpacing(probabilities, framesPerSecond);
    const Trail trail = bestChains(probabilities, spacing);
    const auto lastBeats = trail.scores.end() - std::min<std::ptrdiff_t>(spacing, std::ssize(trail.scores));
    std::vector<int> beats;
    int frame = static_cast<int>(std::max_element(lastBeats, trail.scores.end()) - trail.scores.begin());
    while (frame != -1) {
        beats.push_back(frame);
        frame = trail.previous[frame];
    }
    std::reverse(beats.begin(), beats.end());
    return beats;
}

}
