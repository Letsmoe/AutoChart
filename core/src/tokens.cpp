#include "autochart/tokens.hpp"

#include <algorithm>

namespace autochart {
namespace {

std::vector<int> pastTokens(const TokenSpec& spec, const std::vector<Instant>& instants, int windowStartFrame) {
    const int pastStartFrame = windowStartFrame - spec.windowFrames;
    std::vector<int> tokens;
    for (const Instant& instant : instants) {
        if (instant.frame < pastStartFrame || instant.frame >= windowStartFrame) {
            continue;
        }
        tokens.push_back(spec.pastTimeBase + instant.frame - pastStartFrame);
        tokens.push_back(handToken(spec, Hand::Left, instant.left));
        tokens.push_back(handToken(spec, Hand::Right, instant.right));
    }
    return tokens;
}

}

int noteIndex(const Note& note) {
    return note.row * columnCount * directionCount + note.column * directionCount + note.direction;
}

Note noteFromIndex(int index) {
    return Note{
        .column = index / directionCount % columnCount,
        .row = index / (columnCount * directionCount),
        .direction = index % directionCount,
    };
}

int handToken(const TokenSpec& spec, Hand hand, const std::optional<Note>& note) {
    int noneToken = spec.rightNone;
    if (hand == Hand::Left) {
        noneToken = spec.leftNone;
    }
    if (!note) {
        return noneToken;
    }
    return noneToken + 1 + noteIndex(*note);
}

std::vector<int> promptTokens(const TokenSpec& spec, const std::vector<Instant>& instants, int windowStartFrame, Difficulty difficulty,
                              int tokenBudget) {
    const std::vector<int> context = pastTokens(spec, instants, windowStartFrame);
    // BOS, DIFFICULTY and SEP.
    const int contextBudget = std::max(0, tokenBudget - 3) / tokensPerInstant * tokensPerInstant;
    const int excess = std::max(0, static_cast<int>(context.size()) - contextBudget);

    std::vector<int> prompt{spec.bos, spec.difficultyBase + static_cast<int>(difficulty)};
    prompt.insert(prompt.end(), context.begin() + excess, context.end());
    prompt.push_back(spec.sep);
    return prompt;
}

}
