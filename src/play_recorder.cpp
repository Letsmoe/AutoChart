#include "play_recorder.hpp"

#include "autochart/chart.hpp"
#include "autochart/community_levels.hpp"
#include "autochart/play_recording.hpp"
#include "main.hpp"
#include "paths.hpp"
#include "score_reports.hpp"

#include "beatsaber-hook/shared/hooking.hpp"
#include "custom-types/shared/delegate.hpp"
#include "songcore/shared/SongCore.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/CutScoreBuffer.hpp"
#include "GlobalNamespace/GameMode.hpp"
#include "GlobalNamespace/GameplayCoreInstaller.hpp"
#include "GlobalNamespace/GameplayCoreSceneSetupData.hpp"
#include "GlobalNamespace/GameplayModifiers.hpp"
#include "GlobalNamespace/GoodCutScoringElement.hpp"
#include "GlobalNamespace/IAudioTimeSource.hpp"
#include "GlobalNamespace/LevelCompletionResults.hpp"
#include "GlobalNamespace/MissScoringElement.hpp"
#include "GlobalNamespace/NoteController.hpp"
#include "GlobalNamespace/NoteCutInfo.hpp"
#include "GlobalNamespace/NoteData.hpp"
#include "GlobalNamespace/PlayerSpecificSettings.hpp"
#include "GlobalNamespace/PlayerTransforms.hpp"
#include "GlobalNamespace/PrepareLevelCompletionResults.hpp"
#include "GlobalNamespace/Saber.hpp"
#include "GlobalNamespace/SaberManager.hpp"
#include "GlobalNamespace/ScoreController.hpp"
#include "GlobalNamespace/StandardLevelFinishedController.hpp"
#include "GlobalNamespace/StandardLevelScenesTransitionSetupData.hpp"
#include "UnityEngine/Application.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector3.hpp"

#include <map>
#include <optional>
#include <utility>

namespace autochart {
namespace {

using GlobalNamespace::NoteData;
using NoteType = GlobalNamespace::NoteData_GameplayType;
using LevelEndState = GlobalNamespace::LevelCompletionResultsBase_LevelEndStateType;

// Ten minutes.
constexpr std::size_t expectedFrames = 36'000;

struct Run {
    PlayRecording recording;
    // Good cuts whose swing still goes on, by their place among the events.
    std::map<NoteData*, std::size_t> openCuts;
    // Null before the song starts.
    UnityW<GlobalNamespace::AudioTimeSyncController> clock;
    UnityW<GlobalNamespace::PlayerTransforms> player;
};

// Empty while nothing is recorded.
std::optional<Run> run;
// While the game collects the results of a level that was played to its end in the solo mode.
bool isSoloLevelFinishing = false;

// A failure in here only costs the recording.
template <typename Work>
void guarded(const char* task, const Work& work) {
    try {
        work();
    } catch (const std::exception& failure) {
        logger.error("Could not {}: {}", task, failure.what());
        run.reset();
    }
}

PlayPoint pointOf(const UnityEngine::Vector3& position) {
    return {position.x, position.y, position.z};
}

PlayPose poseOf(const UnityEngine::Vector3& position, const UnityEngine::Quaternion& rotation) {
    return {.position = pointOf(position), .rotation = {rotation.x, rotation.y, rotation.z, rotation.w}};
}

PlayPose poseOf(GlobalNamespace::Saber* saber) {
    auto transform = saber->get_transform();
    return poseOf(transform->get_position(), transform->get_rotation());
}

// Empty for levels that did not come from the site.
std::string hashOfLevel(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    const auto* level = SongCore::API::Loading::GetLevelByLevelID(static_cast<std::string>(setup->beatmapLevel->levelID));
    if (!level) {
        return "";
    }
    std::filesystem::path folder(static_cast<std::string>(level->get_customLevelPath()));
    if (folder.filename().empty()) {
        folder = folder.parent_path();
    }
    return InstalledVersions(paths::communityVersions).hashOf(folder.filename().string());
}

bool isNormalPlay(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    return setup->beatmapKey.characteristic == GlobalNamespace::BeatmapCharacteristic::Standard && setup->gameplayModifiers &&
           setup->gameplayModifiers->IsWithoutModifiers() && !setup->practiceSettings;
}

void prepareRun(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    run.reset();
    if (!setup || !setup->beatmapLevel || !ScoreReports::instance().takesPart()) {
        return;
    }
    if (!isNormalPlay(setup)) {
        logger.info("Not recorded: another mode, modifiers or practice");
        return;
    }
    const std::string levelHash = hashOfLevel(setup);
    if (levelHash.empty()) {
        logger.info("Not recorded: the level did not come from the site");
        return;
    }
    run.emplace();
    PlayRecording& recording = run->recording;
    recording.levelHash = levelHash;
    recording.characteristic = "Standard";
    recording.difficulty = difficultyName(static_cast<Difficulty>(static_cast<int>(setup->beatmapKey.difficulty)));
    recording.isLeftHanded = setup->playerSpecificSettings->get_leftHanded();
    recording.modVersion = VERSION;
    recording.gameVersion = static_cast<std::string>(UnityEngine::Application::get_version());
    recording.frames.reserve(expectedFrames);
}

void startRun(GlobalNamespace::AudioTimeSyncController* clock) {
    if (!run) {
        return;
    }
    run->clock = clock;
    run->player = UnityEngine::Object::FindObjectOfType<GlobalNamespace::PlayerTransforms*>();
}

bool isSongPlaying() {
    return run && run->clock && run->player && run->clock->get_state() == GlobalNamespace::IAudioTimeSource_State::Playing;
}

void addFrame(GlobalNamespace::SaberManager* sabers) {
    if (!isSongPlaying()) {
        return;
    }
    std::vector<PlayFrame>& frames = run->recording.frames;
    const double seconds = run->clock->get_songTime();
    if (!isFrameDue(frames, seconds)) {
        return;
    }
    frames.push_back({.seconds = seconds,
                      .head = poseOf(run->player->get_headWorldPos(), run->player->get_headWorldRot()),
                      .leftSaber = poseOf(sabers->get_leftSaber()),
                      .rightSaber = poseOf(sabers->get_rightSaber())});
}

PlayEvent eventOf(PlayEventKind kind, NoteData* note) {
    return {
        .kind = kind,
        .isLink = note->get_gameplayType() == NoteType::BurstSliderElement,
        .color = static_cast<int>(note->get_colorType()),
        .column = note->get_lineIndex(),
        .row = static_cast<int>(note->get_noteLineLayer()),
        .noteSeconds = note->get_time(),
        .seconds = run->clock->get_songTime(),
    };
}

PlayEventKind kindOf(const GlobalNamespace::NoteCutInfo& cut) {
    if (cut.noteData->get_gameplayType() == NoteType::Bomb) {
        return PlayEventKind::Bomb;
    }
    if (cut.speedOK && cut.directionOK && cut.saberTypeOK && !cut.wasCutTooSoon) {
        return PlayEventKind::Cut;
    }
    return PlayEventKind::BadCut;
}

void addCut(const GlobalNamespace::NoteCutInfo& cut) {
    if (!run || !run->clock || !cut.noteData) {
        return;
    }
    PlayEvent event = eventOf(kindOf(cut), cut.noteData);
    event.saberSpeed = cut.saberSpeed;
    event.cutPoint = pointOf(cut.cutPoint);
    event.cutDistance = cut.cutDistanceToCenter;
    std::vector<PlayEvent>& events = run->recording.events;
    if (event.kind == PlayEventKind::Cut) {
        run->openCuts[cut.noteData] = events.size();
    }
    events.push_back(event);
}

// The swing behind the note belongs to its score, so the ratings come later than the cut.
void rateCut(GlobalNamespace::GoodCutScoringElement* cut) {
    const auto open = run->openCuts.find(cut->get_noteData());
    if (open == run->openCuts.end()) {
        return;
    }
    PlayEvent& event = run->recording.events.at(open->second);
    event.beforeRating = cut->_cutScoreBuffer->get_beforeCutSwingRating();
    event.afterRating = cut->_cutScoreBuffer->get_afterCutSwingRating();
    run->openCuts.erase(open);
}

void addScored(GlobalNamespace::ScoringElement* element) {
    if (!run || !run->clock) {
        return;
    }
    if (auto* cut = i2c::try_cast<GlobalNamespace::GoodCutScoringElement*>(element)) {
        rateCut(cut);
        return;
    }
    const bool isMiss = i2c::try_cast<GlobalNamespace::MissScoringElement*>(element) != nullptr;
    if (isMiss && element->get_noteData()->get_gameplayType() != NoteType::Bomb) {
        run->recording.events.push_back(eventOf(PlayEventKind::Miss, element->get_noteData()));
    }
}

void listenToScores(GlobalNamespace::ScoreController* controller) {
    if (!run) {
        return;
    }
    using Scored = System::Action_1<GlobalNamespace::ScoringElement*>;
    controller->add_scoringForNoteFinishedEvent(custom_types::MakeDelegate<Scored*>(std::function<void(GlobalNamespace::ScoringElement*)>(
        [](GlobalNamespace::ScoringElement* element) { guarded("record a score", [&] { addScored(element); }); })));
}

void addWall() {
    if (!run || !run->clock) {
        return;
    }
    const float seconds = run->clock->get_songTime();
    run->recording.events.push_back({.kind = PlayEventKind::WallStart, .noteSeconds = seconds, .seconds = seconds});
}

// Left and restarted levels end here too, and are not kept.
void endRun(GlobalNamespace::LevelCompletionResults* results) {
    std::optional<Run> finished = std::exchange(run, std::nullopt);
    if (!finished || !results || !isSoloLevelFinishing) {
        return;
    }
    if (results->levelEndStateType != LevelEndState::Cleared || results->invalidated) {
        return;
    }
    finished->recording.score = results->score.multiplied;
    ScoreReports::instance().add(finished->recording);
}

MAKE_HOOK_MATCH(prepareRunHook, &GlobalNamespace::GameplayCoreInstaller::InstallBindings, void,
                GlobalNamespace::GameplayCoreInstaller* self) {
    guarded("prepare the recording", [&] { prepareRun(self->_sceneSetupData); });
    prepareRunHook(self);
}

MAKE_HOOK_MATCH(startRunHook, &GlobalNamespace::AudioTimeSyncController::StartSong, void, GlobalNamespace::AudioTimeSyncController* self,
                float startTimeOffset) {
    startRunHook(self, startTimeOffset);
    guarded("start the recording", [&] { startRun(self); });
}

// The game has just read the blades' positions for its own cuts.
MAKE_HOOK_MATCH(updateSabersHook, &GlobalNamespace::SaberManager::Update, void, GlobalNamespace::SaberManager* self) {
    updateSabersHook(self);
    guarded("record a frame", [&] { addFrame(self); });
}

MAKE_HOOK_MATCH(cutNoteHook, &GlobalNamespace::NoteController::SendNoteWasCutEvent, void, GlobalNamespace::NoteController* self,
                by_ref<GlobalNamespace::NoteCutInfo const> noteCutInfo) {
    guarded("record a cut", [&] { addCut(*noteCutInfo); });
    cutNoteHook(self, noteCutInfo);
}

MAKE_HOOK_MATCH(startScoresHook, &GlobalNamespace::ScoreController::Start, void, GlobalNamespace::ScoreController* self) {
    startScoresHook(self);
    guarded("follow the scores", [&] { listenToScores(self); });
}

MAKE_HOOK_MATCH(enterWallHook, &GlobalNamespace::ScoreController::HandlePlayerHeadDidEnterObstacles, void,
                GlobalNamespace::ScoreController* self) {
    enterWallHook(self);
    guarded("record a wall", addWall);
}

MAKE_HOOK_MATCH(finishLevelHook, &GlobalNamespace::StandardLevelFinishedController::StartLevelFinished, void,
                GlobalNamespace::StandardLevelFinishedController* self) {
    isSoloLevelFinishing = self->_standardLevelSceneSetupData->get_gameMode() == GlobalNamespace::GameMode::Solo;
    finishLevelHook(self);
    isSoloLevelFinishing = false;
}

// The game calls this for every end of a level. StandardLevelScenesTransitionSetupData::Finish would have the
// results too, but the compiler has built it into its callers, so a hook of it never runs.
MAKE_HOOK_MATCH(takeResultsHook, &GlobalNamespace::PrepareLevelCompletionResults::FillLevelCompletionResults,
                GlobalNamespace::LevelCompletionResults*, GlobalNamespace::PrepareLevelCompletionResults* self,
                GlobalNamespace::LevelCompletionResultsBase_LevelEndStateType endState,
                GlobalNamespace::LevelCompletionResultsBase_LevelEndAction endAction) {
    GlobalNamespace::LevelCompletionResults* results = takeResultsHook(self, endState, endAction);
    guarded("keep the recording", [&] { endRun(results); });
    return results;
}

}

void installPlayRecorder() {
    INSTALL_HOOK(logger, prepareRunHook);
    INSTALL_HOOK(logger, startRunHook);
    INSTALL_HOOK(logger, updateSabersHook);
    INSTALL_HOOK(logger, cutNoteHook);
    INSTALL_HOOK(logger, startScoresHook);
    INSTALL_HOOK(logger, enterWallHook);
    INSTALL_HOOK(logger, finishLevelHook);
    INSTALL_HOOK(logger, takeResultsHook);
}

}
