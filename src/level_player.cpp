#include "level_player.hpp"

#include "background_work.hpp"
#include "main.hpp"
#include "menu.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "bsml/shared/Helpers/getters.hpp"
#include "custom-types/shared/delegate.hpp"
#include "songcore/shared/SongCore.hpp"

#include "GlobalNamespace/BeatmapKey.hpp"
#include "GlobalNamespace/ColorSchemesSettings.hpp"
#include "GlobalNamespace/EnvironmentsListModel.hpp"
#include "GlobalNamespace/GameMode.hpp"
#include "GlobalNamespace/GameplayAdditionalInformation.hpp"
#include "GlobalNamespace/GameplayModifiers.hpp"
#include "GlobalNamespace/LevelCompletionResults.hpp"
#include "GlobalNamespace/MainFlowCoordinator.hpp"
#include "GlobalNamespace/MenuTransitionsHelper.hpp"
#include "GlobalNamespace/PlayerData.hpp"
#include "GlobalNamespace/PlayerDataModel.hpp"
#include "GlobalNamespace/PlayerLevelStatsData.hpp"
#include "GlobalNamespace/PlayerSpecificSettings.hpp"
#include "GlobalNamespace/RankModel.hpp"
#include "GlobalNamespace/SoloFreePlayFlowCoordinator.hpp"
#include "GlobalNamespace/StandardLevelScenesTransitionSetupData.hpp"

namespace autochart {
namespace {

using CustomLevel = SongCore::SongLoader::CustomBeatmapLevel;
using Message = std::function<void(const std::string&)>;
using LevelEndState = GlobalNamespace::LevelCompletionResultsBase_LevelEndStateType;

struct LevelStart {
    std::filesystem::path folder;
    Difficulty difficulty;
    Message onMessage;
};

// Pressing Play again while a level loads must not start it twice.
bool isStartPending = false;

// The solo mode's flow coordinator has everything a level start needs.
GlobalNamespace::SoloFreePlayFlowCoordinator* soloMode() {
    return BSML::Helpers::GetMainFlowCoordinator()->_soloFreePlayFlowCoordinator;
}

GlobalNamespace::BeatmapKey beatmapKey(CustomLevel* level, Difficulty difficulty) {
    return {GlobalNamespace::BeatmapCharacteristic::Standard, GlobalNamespace::BeatmapDifficulty(static_cast<int>(difficulty)),
            level->levelID, GlobalNamespace::GameplayType::BeatSaber};
}

// Null while the level is not loaded or was never played.
GlobalNamespace::PlayerLevelStatsData* levelStatistics(const std::filesystem::path& levelFolder, Difficulty difficulty) {
    CustomLevel* level = SongCore::API::Loading::GetLevelByPath(levelFolder);
    if (!level) {
        return nullptr;
    }
    const GlobalNamespace::BeatmapKey key = beatmapKey(level, difficulty);
    return soloMode()->playerDataModel->get_playerData()->TryGetPlayerLevelStatsData(by_ref(key));
}

void saveResult(CustomLevel* level, Difficulty difficulty, GlobalNamespace::LevelCompletionResults* results) {
    const GlobalNamespace::BeatmapKey key = beatmapKey(level, difficulty);
    GlobalNamespace::PlayerDataModel* playerDataModel = soloMode()->playerDataModel;
    GlobalNamespace::PlayerLevelStatsData* statistics = playerDataModel->get_playerData()->GetOrCreatePlayerLevelStatsData(by_ref(key));
    statistics->IncreaseNumberOfGameplays();
    if (results->levelEndStateType == LevelEndState::Cleared) {
        statistics->UpdateScoreData(results->score.modified, results->maxCombo, results->fullCombo, results->rank);
    }
    playerDataModel->FireAsyncSaveAndForget();
}

std::string resultText(GlobalNamespace::LevelCompletionResults* results) {
    if (results->levelEndStateType == LevelEndState::Failed) {
        return "Failed. Try it again?";
    }
    if (results->levelEndStateType != LevelEndState::Cleared) {
        return "";
    }
    const int percent = 100 * static_cast<std::int64_t>(results->score.modified) / std::max(1, results->score.maxModified);
    const std::string rank = GlobalNamespace::RankModel::GetRankName(results->rank);
    return "Cleared: " + std::to_string(percent) + "%, rank " + rank + ", " + std::to_string(results->missedCutsCount) + " missed";
}

void finishLevel(CustomLevel* level, const LevelStart& start, GlobalNamespace::LevelCompletionResults* results) {
    resumeBackgroundWork();
    saveResult(level, start.difficulty, results);
    start.onMessage(resultText(results));
}

void startLevel(CustomLevel* level, const LevelStart& start) {
    using Finished = System::Action_2<GlobalNamespace::StandardLevelScenesTransitionSetupData*, GlobalNamespace::LevelCompletionResults*>;
    using FinishedFunction =
        std::function<void(GlobalNamespace::StandardLevelScenesTransitionSetupData*, GlobalNamespace::LevelCompletionResults*)>;

    logger.info("Starting {} at {}", static_cast<std::string>(level->levelID), difficultyName(start.difficulty));
    pauseBackgroundWork();
    GlobalNamespace::SoloFreePlayFlowCoordinator* solo = soloMode();
    GlobalNamespace::PlayerData* playerData = solo->playerDataModel->get_playerData();
    GlobalNamespace::ColorSchemesSettings* colors = playerData->colorSchemesSettings;
    const GlobalNamespace::BeatmapKey key = beatmapKey(level, start.difficulty);

    auto* finished = custom_types::MakeDelegate<Finished*>(
        FinishedFunction([level, start](GlobalNamespace::StandardLevelScenesTransitionSetupData*,
                                        GlobalNamespace::LevelCompletionResults* results) { finishLevel(level, start, results); }));
    // The game calls this at every restart without checking for null.
    auto* restarted = custom_types::MakeDelegate<Finished*>(
        FinishedFunction([](GlobalNamespace::StandardLevelScenesTransitionSetupData*, GlobalNamespace::LevelCompletionResults*) {}));
    solo->_menuTransitionsHelper->StartStandardLevel(
        GlobalNamespace::GameMode::Solo, by_ref(key), level, playerData->overrideEnvironmentSettings, colors->GetOverrideColorScheme(),
        colors->ShouldOverrideLightshowColors(), playerData->gameplayModifiers, playerData->playerSpecificSettings, nullptr,
        solo->_environmentsListModel,
        GlobalNamespace::GameplayAdditionalInformation::New_ctor("Menu", false, false, GlobalNamespace::PlaymodeOptions::Default, nullptr,
                                                                 false, "", false),
        nullptr, nullptr, finished, restarted, nullptr);
}

// Returns whether SongCore knows the level.
bool startIfLoaded(const LevelStart& start) {
    CustomLevel* level = SongCore::API::Loading::GetLevelByPath(start.folder);
    if (!level) {
        return false;
    }
    // Leaving the menu panel means the player is doing something else now.
    if (isMenuOpen()) {
        start.onMessage("");
        startLevel(level, start);
    }
    return true;
}

// While SongCore refreshes, it already finds new levels by their folder but not by their ID. The game crashes
// when a level starts in between.
void whenLevelsAreLoaded(const std::function<void()>& work) {
    if (!SongCore::API::Loading::AreSongsRefreshing()) {
        work();
        return;
    }
    BSML::MainThreadScheduler::ScheduleUntil([] { return !SongCore::API::Loading::AreSongsRefreshing(); }, work);
}

void startAfterRefresh(const LevelStart& start) {
    isStartPending = false;
    if (!startIfLoaded(start)) {
        logger.error("SongCore did not load {}", start.folder.string());
        start.onMessage("The game could not load this level.");
    }
}

// The last refresh may have looked at the folder before the level was there.
void startOrRefresh(const LevelStart& start) {
    if (startIfLoaded(start)) {
        isStartPending = false;
        return;
    }
    if (!SongCore::API::Loading::RefreshSongs(false).valid()) {
        isStartPending = false;
        logger.error("SongCore's song loader is not running");
        start.onMessage("Restart the game to play this level.");
        return;
    }
    whenLevelsAreLoaded([start] { startAfterRefresh(start); });
}

}

void loadNewLevels() {
    SongCore::API::Loading::RefreshSongs(false);
}

void playLevel(const std::filesystem::path& levelFolder, Difficulty difficulty, const Message& onMessage) {
    if (isStartPending) {
        return;
    }
    isStartPending = true;
    if (SongCore::API::Loading::AreSongsRefreshing()) {
        onMessage("Loading the level");
    }
    whenLevelsAreLoaded([start = LevelStart{levelFolder, difficulty, onMessage}] { startOrRefresh(start); });
}

bool wasPlayed(const std::filesystem::path& levelFolder, Difficulty difficulty) {
    return levelStatistics(levelFolder, difficulty) != nullptr;
}

std::string scoreText(const std::filesystem::path& levelFolder, Difficulty difficulty) {
    GlobalNamespace::PlayerLevelStatsData* statistics = levelStatistics(levelFolder, difficulty);
    if (!statistics) {
        return "Not played yet";
    }
    if (!statistics->get_validScore()) {
        return "Not cleared yet";
    }
    const std::string rank = GlobalNamespace::RankModel::GetRankName(statistics->get_maxRank());
    return "Best score: " + std::to_string(statistics->get_highScore()) + ", rank " + rank;
}

}
