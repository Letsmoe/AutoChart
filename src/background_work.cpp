#include "background_work.hpp"

#include "account.hpp"
#include "community_library.hpp"
#include "importer.hpp"
#include "level_boards.hpp"
#include "saber_library.hpp"
#include "score_reports.hpp"

namespace autochart {

void pauseBackgroundWork() {
    Importer::instance().pause();
    CommunityLibrary::instance().pause();
    SaberLibrary::instance().pause();
    Account::instance().pause();
    ScoreReports::instance().pause();
    LevelBoards::instance().pause();
}

void resumeBackgroundWork() {
    Importer::instance().resume();
    CommunityLibrary::instance().resume();
    SaberLibrary::instance().resume();
    Account::instance().resume();
    ScoreReports::instance().resume();
    LevelBoards::instance().resume();
}

}
