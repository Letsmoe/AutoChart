#include "ghost_stage.hpp"

#include "accessible_run.hpp"
#include "autochart/chart.hpp"
#include "autochart/ghost_playback.hpp"
#include "ghost_race.hpp"
#include "level_queue.hpp"
#include "main.hpp"
#include "menu_widgets.hpp"
#include "saber_library.hpp"
#include "saber_model.hpp"
#include "site_level.hpp"

#include "beatsaber-hook/shared/hooking.hpp"
#include "beatsaber-hook/shared/safeptr.hpp"
#include "bsml/shared/BSML-Lite.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/BeatmapObjectSpawnController.hpp"
#include "GlobalNamespace/BeatmapObjectSpawnMovementData.hpp"
#include "GlobalNamespace/ColorScheme.hpp"
#include "GlobalNamespace/GameplayCoreInstaller.hpp"
#include "GlobalNamespace/GameplayCoreSceneSetupData.hpp"
#include "GlobalNamespace/IAudioTimeSource.hpp"
#include "GlobalNamespace/NoteLineLayer.hpp"
#include "GlobalNamespace/PlayerSpecificSettings.hpp"
#include "GlobalNamespace/PracticeSettings.hpp"
#include "GlobalNamespace/SaberManager.hpp"
#include "GlobalNamespace/ScoreController.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Quaternion.hpp"
#include "UnityEngine/Transform.hpp"
#include "UnityEngine/Vector3.hpp"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <memory>
#include <optional>

namespace autochart {
namespace {

// Metres, from where the player stands: above the notes, which come from below it.
constexpr float labelHeight = 3.4f;
constexpr float labelDistance = 7;
// Enough to see them, but not to take them for the player's own. Front and back of a saber add up.
constexpr float saberOpacity = 0.35f;

constexpr float labelScale = 0.018f;

constexpr Box nameBox{0, 12, 120, 24};
constexpr Box differenceBox{0, -8, 120, 44};
constexpr float nameFontSize = 10;
constexpr float differenceFontSize = 20;

constexpr std::size_t differenceCharacters = 16;

// The name of the raced player and the difference in score. Writes new numbers without allocating.
class Label {
public:
    explicit Label(const std::string& playerName)
        : canvas(BSML::Lite::CreateCanvas()), characters(static_cast<Array<char16_t>*>(ArrayW<char16_t>(differenceCharacters))) {
        auto transform = canvas->get_transform();
        transform->SetPositionAndRotation({0, labelHeight, labelDistance}, UnityEngine::Quaternion::get_identity());
        transform->set_localScale({labelScale, labelScale, labelScale});
        auto* name = addText(transform, nameFontSize, nameBox, mutedColor);
        name->set_richText(false);
        name->set_text(playerName);
        difference = addText(transform, differenceFontSize, differenceBox, activeColor);
    }

    void show(int ahead) {
        if (ahead == shown) {
            return;
        }
        shown = ahead;
        ArrayW<char16_t> buffer(characters.ptr());
        const std::size_t length = writeDifference(ahead, buffer.ref_to());
        difference->SetCharArray(buffer, 0, static_cast<int>(length));
        difference->set_color(colorOf(ahead));
    }

    void destroy() {
        if (canvas) {
            UnityEngine::Object::Destroy(canvas.ptr());
        }
    }

private:
    static UnityEngine::Color colorOf(int ahead) {
        if (ahead > 0) {
            return cyanColor;
        }
        if (ahead < 0) {
            return pinkColor;
        }
        return activeColor;
    }

    safe_ptr<UnityEngine::GameObject*> canvas;
    safe_ptr<Array<char16_t>*> characters;
    UnityW<HMUI::CurvedTextMeshPro> difference;
    int shown = INT_MIN;
};

// What a level that is raced needs; all of it is made before the song starts.
struct Race {
    GhostReplay replay;
    std::vector<PlayFrame> frames;
    ScoreTimeline scores;
    // Of the left and the right saber.
    std::array<Triple, 2> colors{};
    std::optional<SaberMesh> saber;
    bool hasTexts = true;
    // It is shown in the level it was prepared for only.
    bool isStarted = false;

    UnityW<GlobalNamespace::AudioTimeSyncController> clock;
    UnityW<GlobalNamespace::ScoreController> score;
    UnityW<GlobalNamespace::BeatmapObjectSpawnController> spawner;
    std::optional<SaberModel> left;
    std::optional<SaberModel> right;
    std::optional<Label> label;
    // Metres to raise the ghost to the height of this player's notes, once the game knows it.
    std::optional<float> raisedBy;
};

std::unique_ptr<Race> race;

// A failure in here only costs the ghost.
template <typename Work>
void guarded(const char* task, const Work& work) {
    try {
        work();
    } catch (const std::exception& failure) {
        logger.error("Could not {}: {}", task, failure.what());
        race.reset();
    }
}

void removeRace() {
    if (!race) {
        return;
    }
    if (race->left) {
        race->left->destroy();
    }
    if (race->right) {
        race->right->destroy();
    }
    if (race->label) {
        race->label->destroy();
    }
    race.reset();
}

double startSecondsOf(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    if (!setup->practiceSettings) {
        return 0;
    }
    return setup->practiceSettings->get_startSongTime();
}

std::optional<GhostReplay> replayFor(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    if (!setup || !setup->beatmapLevel || setup->beatmapKey.characteristic != GlobalNamespace::BeatmapCharacteristic::Standard) {
        return std::nullopt;
    }
    const std::string levelHash = siteHashOfLevel(setup);
    if (levelHash.empty()) {
        return std::nullopt;
    }
    const auto difficulty = static_cast<Difficulty>(static_cast<int>(setup->beatmapKey.difficulty));
    return GhostRace::instance().replayFor(levelHash, std::string(difficultyName(difficulty)));
}

// The ghost played another level than a changed one, and no workout or playlist is a race.
bool isRaceable() {
    return !isRunChanged() && LevelQueue::instance().run().state() != RunState::Playing;
}

Triple tripleOf(const UnityEngine::Color& color) {
    return {color.r, color.g, color.b};
}

std::array<Triple, 2> saberColors(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    if (!setup->colorScheme) {
        return {usualColors.left, usualColors.right};
    }
    return {tripleOf(setup->colorScheme->get_saberAColor()), tripleOf(setup->colorScheme->get_saberBColor())};
}

// The design that the player chose, or a plain one for the game's own, which cannot be made see-through.
std::optional<SaberMesh> ghostSaber() {
    const SaberShelf& shelf = SaberLibrary::instance().shelf();
    if (std::optional<SaberMesh> chosen = shelf.mesh(shelf.settings().saber, std::nullopt)) {
        return chosen;
    }
    return shelf.mesh({.source = SaberSource::Own, .id = "classic"}, std::nullopt);
}

void prepareRace(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    removeRace();
    std::optional<GhostReplay> replay = replayFor(setup);
    if (!replay || !isRaceable()) {
        return;
    }
    const PlayRecording& recording = *replay->recording;
    std::vector<PlayFrame> frames = recording.frames;
    if (recording.isLeftHanded != setup->playerSpecificSettings->get_leftHanded()) {
        mirrorSabers(frames);
    }
    ScoreTimeline scores(recording, startSecondsOf(setup));
    race = std::make_unique<Race>(Race{.replay = std::move(*replay),
                                       .frames = std::move(frames),
                                       .scores = std::move(scores),
                                       .colors = saberColors(setup),
                                       .saber = ghostSaber()});
    race->hasTexts = !setup->playerSpecificSettings->get_noTextsAndHuds();
}

// Where it was recorded, but at the height of this player's notes.
void moveSaber(SaberModel& saber, const PlayPose& pose) {
    const auto& [x, y, z, w] = pose.rotation;
    saber.transform()->SetPositionAndRotation({pose.position[0], pose.position[1] + race->raisedBy.value_or(0), pose.position[2]},
                                              {x, y, z, w});
    saber.follow();
}

void showSabers(const std::optional<GhostSabers>& sabers) {
    race->left->setShown(sabers.has_value());
    race->right->setShown(sabers.has_value());
    if (!sabers) {
        return;
    }
    moveSaber(*race->left, sabers->left);
    moveSaber(*race->right, sabers->right);
}

void startRace(GlobalNamespace::AudioTimeSyncController* clock) {
    if (!race || race->isStarted || !race->saber) {
        return;
    }
    race->isStarted = true;
    race->clock = clock;
    race->score = UnityEngine::Object::FindObjectOfType<GlobalNamespace::ScoreController*>();
    race->spawner = UnityEngine::Object::FindObjectOfType<GlobalNamespace::BeatmapObjectSpawnController*>();
    const auto& [leftColor, rightColor] = race->colors;
    race->left.emplace(*race->saber, nullptr, std::nullopt);
    race->right.emplace(*race->saber, nullptr, std::nullopt);
    race->left->setFaintColors(leftColor, rightColor, saberOpacity);
    race->right->setFaintColors(rightColor, leftColor, saberOpacity);
    showSabers(std::nullopt);
    if (race->hasTexts) {
        race->label.emplace(race->replay.playerName);
    }
}

// Raises the ghost to the height of this player's notes, once.
void raise() {
    if (race->raisedBy || !race->spawner || !race->spawner->get_isInitialized()) {
        return;
    }
    auto* movement = race->spawner->get_beatmapObjectSpawnMovementData();
    const std::array<float, 3> rowHeights{movement->HighestJumpPosYForLineLayer(GlobalNamespace::NoteLineLayer::Base),
                                          movement->HighestJumpPosYForLineLayer(GlobalNamespace::NoteLineLayer::Upper),
                                          movement->HighestJumpPosYForLineLayer(GlobalNamespace::NoteLineLayer::Top)};
    race->raisedBy = heightShift(race->replay.recording->events, rowHeights);
}

// Runs in every frame, so nothing in here may allocate or read files.
void followSong() {
    if (!race || !race->clock || !race->left) {
        return;
    }
    if (race->clock->get_state() != GlobalNamespace::IAudioTimeSource_State::Playing) {
        showSabers(std::nullopt);
        return;
    }
    raise();
    const double seconds = race->clock->get_songTime();
    showSabers(ghostSabersAt(race->frames, seconds));
    if (race->label && race->score) {
        race->label->show(race->score->get_multipliedScore() - race->scores.scoreAt(seconds));
    }
}

MAKE_HOOK_MATCH(prepareRaceHook, &GlobalNamespace::GameplayCoreInstaller::InstallBindings, void,
                GlobalNamespace::GameplayCoreInstaller* self) {
    guarded("prepare the ghost", [&] { prepareRace(self->_sceneSetupData); });
    prepareRaceHook(self);
}

MAKE_HOOK_MATCH(startRaceHook, &GlobalNamespace::AudioTimeSyncController::StartSong, void, GlobalNamespace::AudioTimeSyncController* self,
                float startTimeOffset) {
    startRaceHook(self, startTimeOffset);
    guarded("show the ghost", [&] { startRace(self); });
}

MAKE_HOOK_MATCH(moveGhostHook, &GlobalNamespace::SaberManager::Update, void, GlobalNamespace::SaberManager* self) {
    moveGhostHook(self);
    guarded("move the ghost", followSong);
}

}

void installGhostStage() {
    INSTALL_HOOK(logger, prepareRaceHook);
    INSTALL_HOOK(logger, startRaceHook);
    INSTALL_HOOK(logger, moveGhostHook);
}
}
