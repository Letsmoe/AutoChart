#include "model/note_sampler.hpp"

#include "autochart/tokens.hpp"
#include "autochart/weighted_draw.hpp"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace autochart {
namespace {

std::span<const float> scoresOfHand(std::span<const float> scores, Hand hand) {
    const std::size_t choicesPerHand = scores.size() / 2;
    return scores.subspan(static_cast<std::size_t>(hand) * choicesPerHand, choicesPerHand);
}

}

NoteSampler::NoteSampler(const SamplingSpec& spec, unsigned seed, const NoteStyle& style) : spec(spec), random(seed), style(style) {}

std::optional<Note> NoteSampler::sample(std::span<const float> scores, const HandChoice& choice, const PlayabilityMask& mask) {
    const std::span<const float> handScores = scoresOfHand(scores, choice.hand);
    std::vector<std::optional<Note>> candidates;
    std::vector<float> candidateScores;
    if (choice.mayRest) {
        candidates.push_back(std::nullopt);
        candidateScores.push_back(handScores[0] + style.lean(choice.hand, std::nullopt));
    }
    for (std::size_t index = 1; index < handScores.size(); index++) {
        const Note note = noteFromIndex(static_cast<int>(index) - 1);
        if (note.direction == Any && !mayAddDot()) {
            continue;
        }
        if (mask.allows(choice.hand, note, choice.timeSeconds, choice.otherHandNote)) {
            candidates.push_back(note);
            candidateScores.push_back(handScores[index] + style.lean(choice.hand, note));
        }
    }
    if (candidates.empty()) {
        return counted(choice.hand, mask.fallbackNote(choice.hand, choice.timeSeconds, choice.otherHandNote));
    }
    return counted(choice.hand, candidates[drawIndex(candidateScores)]);
}

// The first dots are always allowed, or a chart could not begin with one.
bool NoteSampler::mayAddDot() const {
    constexpr int freeDots = 2;
    return dotCount < freeDots + spec.maxDotShare * noteCount;
}

std::optional<Note> NoteSampler::counted(Hand hand, const std::optional<Note>& note) {
    style.record(hand, note);
    if (note) {
        noteCount++;
        dotCount += note->direction == Any;
    }
    return note;
}

std::size_t NoteSampler::drawIndex(const std::vector<float>& scores) {
    const auto best = std::max_element(scores.begin(), scores.end());
    if (spec.temperature <= 0) {
        return best - scores.begin();
    }
    std::vector<double> weights;
    for (float score : scores) {
        weights.push_back(std::exp((score - *best) / spec.temperature));
    }
    return weightedDraw(std::move(weights), random);
}

}
