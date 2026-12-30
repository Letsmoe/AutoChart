#include "background_work.hpp"

#include "account.hpp"
#include "community_library.hpp"
#include "friend_library.hpp"
#include "ghost_race.hpp"
#include "importer.hpp"
#include "installed_levels.hpp"
#include "level_boards.hpp"
#include "mod_updates.hpp"
#include "playlist_library.hpp"
#include "saber_library.hpp"
#include "score_dares.hpp"
#include "score_reports.hpp"
#include "weekly_challenge.hpp"
#include "workout_library.hpp"

namespace autochart {

void pauseBackgroundWork() {
    Importer::instance().pause();
    CommunityLibrary::instance().pause();
    SaberLibrary::instance().pause();
    Account::instance().pause();
    ScoreReports::instance().pause();
    LevelBoards::instance().pause();
    WeeklyChallenge::instance().pause();
    PlaylistLibrary::instance().pause();
    FriendLibrary::instance().pause();
    GhostRace::instance().pause();
    ScoreDares::instance().pause();
    ModUpdates::instance().pause();
    WorkoutLibrary::instance().cancel();
    InstalledLevels::instance().pause();
}

void resumeBackgroundWork() {
    // The running version does not know the model of the next one.
    if (ModUpdates::instance().state() != UpdateState::Ready) {
        Importer::instance().resume();
    }
    ModUpdates::instance().resume();
    CommunityLibrary::instance().resume();
    SaberLibrary::instance().resume();
    Account::instance().resume();
    ScoreReports::instance().resume();
    LevelBoards::instance().resume();
    WeeklyChallenge::instance().resume();
    PlaylistLibrary::instance().resume();
    FriendLibrary::instance().resume();
    GhostRace::instance().resume();
    ScoreDares::instance().resume();
}

}
