#include "autochart/onset_selection.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>

namespace autochart {
namespace {

// A plateau counts once, at its start.
bool isPeak(std::span<const float> probabilities, int frame, float floor) {
    const float value = probabilities[frame];
    return value >= floor && value > probabilities[frame - 1] && value >= probabilities[frame + 1];
}

bool isSpaced(int frame, const std::vector<int>& others, int spacing) {
    return std::all_of(others.begin(), others.end(), [&](int other) { return std::abs(frame - other) >= spacing; });
}

std::vector<int> candidateFrames(std::span<const float> probabilities, const OnsetWindow& window, float floor) {
    std::vector<int> candidates;
    const int first = std::max(1, window.marginFrames);
    const int end = std::min<int>(probabilities.size() - 1, window.marginFrames + window.windowFrames);
    for (int frame = first; frame < end; frame++) {
        if (isPeak(probabilities, frame, floor)) {
            candidates.push_back(frame);
        }
    }
    return candidates;
}

bool isStronger(const OnsetPeak& first, const OnsetPeak& second) {
    return first.probability > second.probability;
}

std::vector<OnsetPeak> strongestFirst(const std::vector<OnsetPeak>& peaks, const InstantSelection& selection) {
    std::vector<OnsetPeak> usable;
    std::copy_if(peaks.begin(), peaks.end(), std::back_inserter(usable),
                 [&](const OnsetPeak& peak) { return peak.frame >= selection.firstFrame && peak.frame < selection.endFrame; });
    std::stable_sort(usable.begin(), usable.end(), isStronger);
    return usable;
}

}

std::vector<OnsetPeak> onsetPeaks(std::span<const float> probabilities, const OnsetWindow& window, const OnsetPeakSpec& spec) {
    std::vector<int> candidates = candidateFrames(probabilities, window, spec.floor);
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](int first, int second) { return probabilities[first] > probabilities[second]; });

    std::vector<int> kept;
    for (int frame : candidates) {
        if (isSpaced(frame, kept, spec.minGapFrames)) {
            kept.push_back(frame);
        }
    }
    std::sort(kept.begin(), kept.end());

    std::vector<OnsetPeak> peaks;
    for (int frame : kept) {
        peaks.push_back(OnsetPeak{frame - window.marginFrames, probabilities[frame]});
    }
    return peaks;
}

std::vector<int> strongestFrames(std::vector<OnsetPeak> peaks, std::size_t count) {
    std::stable_sort(peaks.begin(), peaks.end(), isStronger);
    peaks.resize(std::min(peaks.size(), count));
    std::vector<int> frames;
    for (const OnsetPeak& peak : peaks) {
        frames.push_back(peak.frame);
    }
    std::sort(frames.begin(), frames.end());
    return frames;
}

std::vector<int> selectInstantFrames(const std::vector<OnsetPeak>& peaks, const InstantSelection& selection, const OnsetPeakSpec& spec) {
    const double usableSeconds = static_cast<double>(selection.endFrame - selection.firstFrame) / selection.framesPerSecond;
    const double expected = selection.instantsPerSecond * std::max(0.0, usableSeconds);
    const std::size_t maximum = static_cast<std::size_t>(std::ceil(spec.maxDensityShare * expected));
    const std::size_t minimum = static_cast<std::size_t>(std::ceil(spec.minDensityShare * expected));

    std::vector<int> taken;
    if (selection.previousFrame) {
        taken.push_back(*selection.previousFrame);
    }
    std::vector<int> kept;
    for (const OnsetPeak& peak : strongestFirst(peaks, selection)) {
        if (kept.size() >= maximum || (peak.probability < spec.threshold && kept.size() >= minimum)) {
            break;
        }
        if (isSpaced(peak.frame, taken, selection.minSpacingFrames)) {
            taken.push_back(peak.frame);
            kept.push_back(peak.frame);
        }
    }
    std::sort(kept.begin(), kept.end());
    return kept;
}

}
