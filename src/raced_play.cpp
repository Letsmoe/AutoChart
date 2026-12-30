#include "raced_play.hpp"

#include "accessible_run.hpp"
#include "community_library.hpp"
#include "ghost_race.hpp"
#include "level_player.hpp"

#include <filesystem>
#include <optional>

namespace autochart {

std::string opponentText(const CommunityLevel& level, Difficulty difficulty) {
    const RaceOpponent* opponent = GhostRace::instance().opponentOn(level.archiveSha256, difficulty);
    if (!opponent) {
        return "";
    }
    if (accessibleOptions().any()) {
        return "Paused";
    }
    return "vs " + opponent->playerName;
}

void playAgainstGhost(const CommunityLevel& level, Difficulty difficulty, const std::function<void(const std::string&)>& onNotice) {
    const std::filesystem::path folder = CommunityLibrary::instance().levelFolder(level);
    // A changed level neither races nor beats a dare.
    if (accessibleOptions().any()) {
        playLevel(folder, difficulty, onNotice);
        return;
    }
    std::optional<RaceOpponent> raced;
    if (const RaceOpponent* opponent = GhostRace::instance().opponentOn(level.archiveSha256, difficulty)) {
        raced = *opponent;
        onNotice("Loading the ghost");
    }
    GhostRace::instance().prepare(level.archiveSha256, difficulty,
                                  [folder, difficulty, raced, onNotice] { playLevel(folder, difficulty, onNotice, raced); });
}

}
