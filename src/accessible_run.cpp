#include "accessible_run.hpp"

#include "beatmap_adapter.hpp"
#include "main.hpp"
#include "paths.hpp"
#include "score_uploads.hpp"

#include "beatsaber-hook/shared/hooking.hpp"
#include "bsml/shared/BSML-Lite.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/GameplayCoreInstaller.hpp"
#include "GlobalNamespace/GameplayCoreSceneSetupData.hpp"
#include "GlobalNamespace/MenuTransitionsHelper.hpp"
#include "GlobalNamespace/PartyFreePlayFlowCoordinator.hpp"
#include "GlobalNamespace/SaberManager.hpp"
#include "GlobalNamespace/SaberType.hpp"
#include "GlobalNamespace/SoloFreePlayFlowCoordinator.hpp"
#include "TMPro/TextAlignmentOptions.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/RectTransform.hpp"
#include "UnityEngine/Transform.hpp"

#include <fstream>

namespace autochart {
namespace {

// Above the far end of the track, out of the notes' way.
constexpr UnityEngine::Vector3 signPosition{0, 3.2f, 8};
constexpr UnityEngine::Color signColor{1, 1, 1, 0.6f};

// What the level that runs, or ran last, was changed by.
AccessibleOptions runOptions;
bool isSignDue = false;
// The last data that was changed, so that a restart does not change it again.
GlobalNamespace::IReadonlyBeatmapData* changedData = nullptr;

void beginRun(const AccessibleOptions& options) {
    runOptions = options;
    allowScoreUploads(!options.any());
}

// A level for one saber already is one handed.
AccessibleOptions optionsFor(const GlobalNamespace::BeatmapKey& key) {
    AccessibleOptions options = accessibleOptions();
    if (key.characteristic == GlobalNamespace::BeatmapCharacteristic::OneSaber) {
        options.oneHand.reset();
    }
    return options;
}

// A failure leaves the level as it is; its score does not count either way.
void changeLevel(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    if (!runOptions.any() || !setup) {
        return;
    }
    isSignDue = true;
    GlobalNamespace::IReadonlyBeatmapData* data = setup->get_transformedBeatmapData();
    if (!data || data == changedData) {
        return;
    }
    try {
        changedData = adaptedBeatmapData(data, runOptions, static_cast<Difficulty>(static_cast<int>(setup->beatmapKey.difficulty)));
        setup->set_transformedBeatmapData(changedData);
    } catch (const std::exception& failure) {
        logger.error("Could not change the level: {}", failure.what());
    }
}

GlobalNamespace::SaberType saberOf(Hand hand) {
    if (hand == Hand::Left) {
        return GlobalNamespace::SaberType::SaberA;
    }
    return GlobalNamespace::SaberType::SaberB;
}

void showSign(UnityEngine::Transform* level) {
    UnityEngine::GameObject* canvas = BSML::Lite::CreateCanvas();
    canvas->get_transform()->SetParent(level, false);
    canvas->get_transform()->set_position(signPosition);
    auto* text = BSML::Lite::CreateText(canvas->get_transform(), notCountedText, 12);
    text->set_alignment(TMPro::TextAlignmentOptions::Center);
    text->set_color(signColor);
    text->get_rectTransform()->set_sizeDelta({200, 16});
}

MAKE_HOOK_MATCH(startStandardHook, &GlobalNamespace::MenuTransitionsHelper::StartStandardLevel, void,
                GlobalNamespace::MenuTransitionsHelper* self, GlobalNamespace::GameMode gameMode,
                by_ref<GlobalNamespace::BeatmapKey const> beatmapKey, GlobalNamespace::BeatmapLevel* beatmapLevel,
                GlobalNamespace::OverrideEnvironmentSettings* overrideEnvironmentSettings,
                GlobalNamespace::ColorScheme* playerOverrideColorScheme, bool playerOverrideLightshowColors,
                GlobalNamespace::GameplayModifiers* gameplayModifiers, GlobalNamespace::PlayerSpecificSettings* playerSpecificSettings,
                GlobalNamespace::PracticeSettings* practiceSettings, GlobalNamespace::EnvironmentsListModel* environmentsListModel,
                GlobalNamespace::GameplayAdditionalInformation* gameplayAdditionalInformation, System::Action* beforeSceneSwitchCallback,
                System::Action_1<Zenject::DiContainer*>* afterSceneSwitchCallback,
                System::Action_2<GlobalNamespace::StandardLevelScenesTransitionSetupData*, GlobalNamespace::LevelCompletionResults*>*
                    levelFinishedCallback,
                System::Action_2<GlobalNamespace::StandardLevelScenesTransitionSetupData*, GlobalNamespace::LevelCompletionResults*>*
                    levelRestartedCallback,
                GlobalNamespace::IBeatmapLevelData* beatmapLevelData) {
    beginRun(optionsFor(*beatmapKey));
    changedData = nullptr;
    startStandardHook(self, gameMode, beatmapKey, beatmapLevel, overrideEnvironmentSettings, playerOverrideColorScheme,
                      playerOverrideLightshowColors, gameplayModifiers, playerSpecificSettings, practiceSettings, environmentsListModel,
                      gameplayAdditionalInformation, beforeSceneSwitchCallback, afterSceneSwitchCallback, levelFinishedCallback,
                      levelRestartedCallback, beatmapLevelData);
}

// Missions and matches against others stay as they are.
MAKE_HOOK_MATCH(startMissionHook, &GlobalNamespace::MenuTransitionsHelper::StartMissionLevel, void,
                GlobalNamespace::MenuTransitionsHelper* self, StringW missionId, by_ref<GlobalNamespace::BeatmapKey const> beatmapKey,
                GlobalNamespace::BeatmapLevel* beatmapLevel, GlobalNamespace::ColorScheme* playerOverrideColorScheme,
                bool playerOverrideLightshowColors, GlobalNamespace::GameplayModifiers* gameplayModifiers,
                ArrayW<GlobalNamespace::MissionObjective*> missionObjectives,
                GlobalNamespace::PlayerSpecificSettings* playerSpecificSettings,
                GlobalNamespace::EnvironmentsListModel* environmentsListModel, System::Action* beforeSceneSwitchCallback,
                System::Action_2<GlobalNamespace::MissionLevelScenesTransitionSetupData*, GlobalNamespace::MissionCompletionResults*>*
                    levelFinishedCallback,
                System::Action_2<GlobalNamespace::MissionLevelScenesTransitionSetupData*, GlobalNamespace::MissionCompletionResults*>*
                    levelRestartedCallback) {
    beginRun({});
    startMissionHook(self, missionId, beatmapKey, beatmapLevel, playerOverrideColorScheme, playerOverrideLightshowColors, gameplayModifiers,
                     missionObjectives, playerSpecificSettings, environmentsListModel, beforeSceneSwitchCallback, levelFinishedCallback,
                     levelRestartedCallback);
}

MAKE_HOOK_MATCH(startMultiplayerHook, &GlobalNamespace::MenuTransitionsHelper::StartMultiplayerLevel, void,
                GlobalNamespace::MenuTransitionsHelper* self, GlobalNamespace::GameMode gameMode,
                by_ref<GlobalNamespace::BeatmapKey const> beatmapKey, GlobalNamespace::BeatmapLevel* beatmapLevel,
                GlobalNamespace::IBeatmapLevelData* beatmapLevelData, GlobalNamespace::ColorScheme* overrideColorScheme,
                GlobalNamespace::GameplayModifiers* gameplayModifiers, GlobalNamespace::PlayerSpecificSettings* playerSpecificSettings,
                GlobalNamespace::EnvironmentsListModel* environmentsListModel, GlobalNamespace::PracticeSettings* practiceSettings,
                StringW backButtonText, bool useTestNoteCutSoundEffects, System::Action* beforeSceneSwitchCallback,
                System::Action_2<GlobalNamespace::MultiplayerLevelScenesTransitionSetupData*, GlobalNamespace::MultiplayerResultsData*>*
                    levelFinishedCallback,
                System::Action_1<GlobalNamespace::DisconnectedReason>* didDisconnectCallback) {
    beginRun({});
    startMultiplayerHook(self, gameMode, beatmapKey, beatmapLevel, beatmapLevelData, overrideColorScheme, gameplayModifiers,
                         playerSpecificSettings, environmentsListModel, practiceSettings, backButtonText, useTestNoteCutSoundEffects,
                         beforeSceneSwitchCallback, levelFinishedCallback, didDisconnectCallback);
}

MAKE_HOOK_MATCH(startTutorialHook, &GlobalNamespace::MenuTransitionsHelper::StartTutorial, void,
                GlobalNamespace::MenuTransitionsHelper* self, GlobalNamespace::PlayerSpecificSettings* playerSpecificSettings,
                System::Action* beforeSceneSwitchCallback) {
    beginRun({});
    startTutorialHook(self, playerSpecificSettings, beforeSceneSwitchCallback);
}

MAKE_HOOK_MATCH(prepareChangedLevelHook, &GlobalNamespace::GameplayCoreInstaller::InstallBindings, void,
                GlobalNamespace::GameplayCoreInstaller* self) {
    changeLevel(self->_sceneSetupData);
    prepareChangedLevelHook(self);
}

// The game itself hides the other saber in levels for one saber.
MAKE_HOOK_MATCH(showSabersHook, &GlobalNamespace::SaberManager::RefreshSabers, void, GlobalNamespace::SaberManager* self) {
    if (runOptions.oneHand && self->_initData) {
        self->_initData->oneSaberMode = true;
        self->_initData->oneSaberType = saberOf(*runOptions.oneHand);
    }
    showSabersHook(self);
}

MAKE_HOOK_MATCH(showSignHook, &GlobalNamespace::AudioTimeSyncController::StartSong, void, GlobalNamespace::AudioTimeSyncController* self,
                float startTimeOffset) {
    showSignHook(self, startTimeOffset);
    if (!isSignDue) {
        return;
    }
    isSignDue = false;
    showSign(self->get_transform());
}

// The game saves statistics and highscores and uploads to its leaderboards in here only.
MAKE_HOOK_MATCH(keepSoloScoreHook, &GlobalNamespace::SoloFreePlayFlowCoordinator::ProcessLevelCompletionResultsAfterLevelDidFinish, void,
                GlobalNamespace::SoloFreePlayFlowCoordinator* self, GlobalNamespace::LevelCompletionResults* levelCompletionResults,
                GlobalNamespace::IReadonlyBeatmapData* transformedBeatmapData, GlobalNamespace::BeatmapKey beatmapKey,
                GlobalNamespace::BeatmapLevel* beatmapLevel, GlobalNamespace::GameplayModifiers* modifiers, bool practice) {
    if (isRunChanged()) {
        return;
    }
    keepSoloScoreHook(self, levelCompletionResults, transformedBeatmapData, beatmapKey, beatmapLevel, modifiers, practice);
}

MAKE_HOOK_MATCH(keepPartyScoreHook, &GlobalNamespace::PartyFreePlayFlowCoordinator::ProcessLevelCompletionResultsAfterLevelDidFinish, void,
                GlobalNamespace::PartyFreePlayFlowCoordinator* self, GlobalNamespace::LevelCompletionResults* levelCompletionResults,
                GlobalNamespace::IReadonlyBeatmapData* transformedBeatmapData, GlobalNamespace::BeatmapKey beatmapKey,
                GlobalNamespace::BeatmapLevel* beatmapLevel, GlobalNamespace::GameplayModifiers* modifiers, bool practice) {
    if (isRunChanged()) {
        return;
    }
    keepPartyScoreHook(self, levelCompletionResults, transformedBeatmapData, beatmapKey, beatmapLevel, modifiers, practice);
}

}

AccessibleOptions accessibleOptions() {
    std::string line;
    std::getline(std::ifstream(paths::accessibilitySetting), line);
    return optionsNamed(line);
}

void setAccessibleOptions(const AccessibleOptions& options) {
    std::ofstream(paths::accessibilitySetting) << optionsText(options);
}

bool isRunChanged() {
    return runOptions.any();
}

void installAccessibleRuns() {
    INSTALL_HOOK(logger, startStandardHook);
    INSTALL_HOOK(logger, startMissionHook);
    INSTALL_HOOK(logger, startMultiplayerHook);
    INSTALL_HOOK(logger, startTutorialHook);
    INSTALL_HOOK(logger, prepareChangedLevelHook);
    INSTALL_HOOK(logger, showSabersHook);
    INSTALL_HOOK(logger, showSignHook);
    INSTALL_HOOK(logger, keepSoloScoreHook);
    INSTALL_HOOK(logger, keepPartyScoreHook);
}

}
