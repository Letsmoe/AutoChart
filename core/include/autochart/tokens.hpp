#pragma once

#include "autochart/chart.hpp"

#include <optional>
#include <vector>

namespace autochart {

// TIME LEFT RIGHT.
inline constexpr int tokensPerInstant = 3;

// Token ids of the model's vocabulary, as its manifest.json gives them. A hand's notes follow its
// "none" token, in the order of noteIndex.
struct TokenSpec {
    int bos = 0;
    int sep = 0;
    int difficultyBase = 0;
    int pastTimeBase = 0;
    int timeBase = 0;
    int leftNone = 0;
    int rightNone = 0;
    int windowFrames = 0;
    int vocabularySize = 0;
};

int noteIndex(const Note& note);
Note noteFromIndex(int index);

int handToken(const TokenSpec& spec, Hand hand, const std::optional<Note>& note);

// BOS, difficulty, the previous window's instants and SEP. The oldest instants are dropped to fit tokenBudget.
std::vector<int> promptTokens(const TokenSpec& spec, const std::vector<Instant>& instants, int windowStartFrame, Difficulty difficulty,
                              int tokenBudget);

}
