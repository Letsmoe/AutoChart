#include "model/event_sampler.hpp"

#include "autochart/weighted_draw.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace autochart {

std::vector<int> EventSpec::slotBases() const {
    std::vector<int> bases(slotChoices.size());
    std::exclusive_scan(slotChoices.begin(), slotChoices.end(), bases.begin(), 0);
    return bases;
}

EventSampler::EventSampler(const EventSpec& spec, unsigned seed)
    : spec(spec), bases(spec.slotBases()), favours(spec.slotChoices.size()), random(seed) {}

void EventSampler::favour(int slot, float score) {
    favours[slot] = score;
}

std::vector<int> EventSampler::sample(std::vector<float> scores, const SlotPermission& isAllowed, const SlotObserver& onTaken) {
    std::vector<int> choices;
    for (int slot = 0; slot < static_cast<int>(bases.size()); slot++) {
        const std::span<const float> slotScores = std::span(scores).subspan(bases[slot], spec.slotChoices[slot]);
        // Both draws take the same random number, so that a favour only adds to what is taken without it, or only
        // takes away from that.
        std::mt19937 sameRandom = random;
        const int taken = draw(slotScores, slot, favours[slot], isAllowed, sameRandom);
        const int choice = draw(slotScores, slot, 0, isAllowed, random);
        choices.push_back(choice);
        if (taken > 0) {
            onTaken(slot, taken);
        }
        const std::size_t row = static_cast<std::size_t>(bases[slot] + choice) * scores.size();
        for (std::size_t later = 0; later < scores.size(); later++) {
            scores[later] += spec.interactions[row + later];
        }
    }
    return choices;
}

int EventSampler::draw(std::span<const float> slotScores, int slot, float favour, const SlotPermission& isAllowed,
                       std::mt19937& random) const {
    std::vector<int> possible{0};
    std::vector<float> scores{slotScores[0]};
    for (int choice = 1; choice < static_cast<int>(slotScores.size()); choice++) {
        if (isAllowed(slot, choice)) {
            possible.push_back(choice);
            scores.push_back(slotScores[choice] + favour);
        }
    }
    const float best = *std::ranges::max_element(scores);
    std::vector<double> weights;
    for (float score : scores) {
        weights.push_back(std::exp((score - best) / spec.temperature));
    }
    return possible[weightedDraw(std::move(weights), random)];
}

}
