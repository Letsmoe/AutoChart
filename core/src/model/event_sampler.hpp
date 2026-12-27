#pragma once

#include <functional>
#include <random>
#include <span>
#include <vector>

namespace autochart {

// One of the two models beside the notes: lights or extras.
struct EventSpec {
    // From this probability on a frame's peak becomes a moment.
    float threshold = 0;
    int minGapFrames = 0;
    double temperature = 1;
    int stateWidth = 0;
    // The number of choices of every slot; choice 0 is "nothing".
    std::vector<int> slotChoices;
    // What a choice made adds to the scores of later slots: one row per earlier choice, all slots in one row.
    std::vector<float> interactions;

    // The first choice of every slot, counted through all slots.
    std::vector<int> slotBases() const;
};

// Whether the slot may take the choice, given what earlier slots took. Never asked about choice 0.
using SlotPermission = std::function<bool(int slot, int choice)>;
// Told about every choice but 0 as it is taken.
using SlotObserver = std::function<void(int slot, int choice)>;

// Draws a moment's choices slot by slot.
class EventSampler {
public:
    // The spec must outlive the sampler.
    EventSampler(const EventSpec& spec, unsigned seed);

    // Has the slot taken more often, or less often with a negative score.
    void favour(int slot, float score);

    // The answer holds the choices made without any favour. The model has to go on from those: one that remembers
    // favoured choices as its own soon makes nothing else.
    std::vector<int> sample(std::vector<float> scores, const SlotPermission& isAllowed, const SlotObserver& onTaken);

private:
    int draw(std::span<const float> slotScores, int slot, float favour, const SlotPermission& isAllowed, std::mt19937& random) const;

    const EventSpec& spec;
    std::vector<int> bases;
    // By slot.
    std::vector<float> favours;
    std::mt19937 random;
};

}
