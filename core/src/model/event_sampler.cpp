#include "model/event_sampler.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace autochart {

std::vector<int> EventSpec::slotBases() const {
    std::vector<int> bases(slotChoices.size());
    std::exclusive_scan(slotChoices.begin(), slotChoices.end(), bases.begin(), 0);
    return bases;
}

EventSampler::EventSampler(const EventSpec& spec, unsigned seed) : spec(spec), bases(spec.slotBases()), random(seed) {}

std::vector<int> EventSampler::sample(std::vector<float> scores, const SlotPermission& isAllowed, const SlotObserver& onTaken) {
    std::vector<int> choices;
    for (int slot = 0; slot < static_cast<int>(bases.size()); slot++) {
        const int choice = draw(std::span(scores).subspan(bases[slot], spec.slotChoices[slot]), slot, isAllowed);
        choices.push_back(choice);
        if (choice > 0) {
            onTaken(slot, choice);
        }
        const std::size_t row = static_cast<std::size_t>(bases[slot] + choice) * scores.size();
        for (std::size_t later = 0; later < scores.size(); later++) {
            scores[later] += spec.interactions[row + later];
        }
    }
    return choices;
}

int EventSampler::draw(std::span<const float> scores, int slot, const SlotPermission& isAllowed) {
    std::vector<int> possible{0};
    float best = scores[0];
    for (int choice = 1; choice < static_cast<int>(scores.size()); choice++) {
        if (isAllowed(slot, choice)) {
            possible.push_back(choice);
            best = std::max(best, scores[choice]);
        }
    }
    std::vector<double> weights;
    for (int choice : possible) {
        weights.push_back(std::exp((scores[choice] - best) / spec.temperature));
    }
    return possible[std::discrete_distribution<std::size_t>(weights.begin(), weights.end())(random)];
}

}
