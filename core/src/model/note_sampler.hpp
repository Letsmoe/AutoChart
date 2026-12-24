#pragma once

#include "autochart/chart.hpp"
#include "autochart/playability.hpp"
#include "model/note_style.hpp"

#include <optional>
#include <random>
#include <span>

namespace autochart {

// What limits one hand's next note.
struct HandChoice {
    Hand hand = Hand::Left;
    double timeSeconds = 0;
    std::optional<Note> otherHandNote;
    bool mayRest = true;
};

struct SamplingSpec {
    // At 0 the likeliest note is taken.
    double temperature = 0;
    // Of a chart's notes. Every dot makes the next one more likely, so charts can end up as nearly all dots.
    double maxDotShare = 1;
};

// Draws one chart's notes from the decoder's scores, leaving out notes that are not playable.
class NoteSampler {
public:
    NoteSampler(const SamplingSpec& spec, unsigned seed, const NoteStyle& style = {});

    // The scores of both hands, each "no note" and then every note by its index. None when the hand rests.
    std::optional<Note> sample(std::span<const float> scores, const HandChoice& choice, const PlayabilityMask& mask);

private:
    std::size_t drawIndex(const std::vector<float>& scores);

    bool mayAddDot() const;
    std::optional<Note> counted(Hand hand, const std::optional<Note>& note);

    SamplingSpec spec;
    std::mt19937 random;
    NoteStyle style;
    int noteCount = 0;
    int dotCount = 0;
};

}
