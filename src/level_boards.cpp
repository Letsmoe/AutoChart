#include "level_boards.hpp"

#include "account.hpp"

#include <memory>

namespace autochart {

LevelBoards& LevelBoards::instance() {
    static LevelBoards boards;
    return boards;
}

void LevelBoards::load(const CommunityLevel& level, Difficulty difficulty, bool isAmongFriends) {
    requestCount++;
    wanted = Request{.level = level, .difficulty = difficulty, .isAmongFriends = isAmongFriends, .number = requestCount};
    loaded.reset();
    failedLoad.clear();
    runner.cancel();
    start();
}

// A request that still runs calls this again when it ends.
void LevelBoards::start() {
    if (isPaused || !wanted) {
        return;
    }
    const auto board = std::make_shared<LevelBoard>();
    runner.start(
        [this, board, request = *wanted, token = Account::instance().token()](const CancellationToken& cancellation,
                                                                              const ProgressCallback&) {
            *board = site.board(request.level, request.difficulty, token, cancellation, request.isAmongFriends);
            return std::string();
        },
        [this, board, number = wanted->number](JobOutcome outcome, const std::string& text) { finish(number, *board, outcome, text); });
}

void LevelBoards::finish(int number, const LevelBoard& board, JobOutcome outcome, const std::string& text) {
    const bool isWanted = wanted && wanted->number == number;
    if (!isWanted || outcome == JobOutcome::Cancelled) {
        start();
        return;
    }
    wanted.reset();
    if (outcome == JobOutcome::Failed) {
        failedLoad = text;
    }
    if (outcome == JobOutcome::Succeeded) {
        loaded = board;
    }
    if (onChanged) {
        onChanged();
    }
}

void LevelBoards::resume() {
    isPaused = false;
    start();
}

void LevelBoards::pause() {
    isPaused = true;
    runner.cancel();
}

}
