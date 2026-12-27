#include "level_decoration.hpp"

#include "autochart/errors.hpp"
#include "decoration/saber_shelf.hpp"
#include "decoration/show_file.hpp"
#include "level_show.hpp"
#include "main.hpp"
#include "paths.hpp"
#include "saber_model.hpp"

#include "beatsaber-hook/shared/hooking.hpp"
#include "songcore/shared/SongCore.hpp"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/ColorManager.hpp"
#include "GlobalNamespace/EnvironmentEffectsFilterPreset.hpp"
#include "GlobalNamespace/GameplayCoreInstaller.hpp"
#include "GlobalNamespace/GameplayCoreSceneSetupData.hpp"
#include "GlobalNamespace/PlayerSpecificSettings.hpp"
#include "GlobalNamespace/Saber.hpp"
#include "GlobalNamespace/SaberModelController.hpp"
#include "GlobalNamespace/SaberMovementData.hpp"
#include "GlobalNamespace/SaberTrail.hpp"
#include "GlobalNamespace/SaberTrailRenderer.hpp"
#include "GlobalNamespace/SaberType.hpp"
#include "UnityEngine/MeshRenderer.hpp"
#include "UnityEngine/Renderer.hpp"

#include <algorithm>
#include <future>
#include <memory>

namespace autochart {
namespace {

using SaberType = GlobalNamespace::SaberType;

// What is known of the level that is being started or played.
struct PlayedLevel {
    std::optional<RecommendedSaber> saber;
    // Large ones take a while to read, so that goes on while the game loads the level.
    std::future<std::unique_ptr<PreparedShow>> show;
    safe_ptr<GlobalNamespace::ColorScheme*> colors;
    safe_ptr<Zenject::DiContainer*> container;
};

struct HeldSaber {
    UnityW<GlobalNamespace::Saber> saber;
    SaberModel model;
};

PlayedLevel playedLevel;
std::unique_ptr<LevelShow> levelShow;
bool hasShowFailed = false;
std::vector<HeldSaber> heldSabers;

// Nothing that goes wrong with decoration may keep the game from starting the level.
template <typename Work>
void guarded(const char* task, const Work& work) {
    try {
        work();
    } catch (const std::exception& failure) {
        logger.error("Could not {}: {}", task, failure.what());
    }
}

// As levels name them. Other mods may add more characteristics.
std::string nameOf(GlobalNamespace::BeatmapCharacteristic characteristic) {
    constexpr std::array<std::string_view, 6> names{"Standard", "OneSaber", "Legacy", "NoArrows", "360Degree", "90Degree"};
    const auto index = static_cast<std::size_t>(static_cast<int>(characteristic));
    if (index < names.size()) {
        return std::string(names.at(index));
    }
    if (const auto added = SongCore::API::Characteristics::GetCharacteristic(characteristic)) {
        return added->serializedName;
    }
    return {};
}

std::string nameOf(GlobalNamespace::BeatmapDifficulty difficulty) {
    constexpr std::array<std::string_view, 5> names{"Easy", "Normal", "Hard", "Expert", "ExpertPlus"};
    return std::string(names.at(static_cast<std::size_t>(static_cast<int>(difficulty))));
}

void clearLevel() {
    levelShow.reset();
    for (HeldSaber& held : heldSabers) {
        held.model.destroy();
    }
    heldSabers.clear();
    playedLevel = {};
}

bool wantsFewerEffects(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    const auto effects = setup->playerSpecificSettings->GetEnvironmentEffectsFilterPreset(setup->beatmapKey.difficulty);
    return effects != GlobalNamespace::EnvironmentEffectsFilterPreset::AllEffects;
}

// The game's own levels have no decoration.
void prepareLevel(GlobalNamespace::GameplayCoreSceneSetupData* setup, Zenject::DiContainer* container) {
    clearLevel();
    if (!setup || !setup->beatmapLevel || !setup->colorScheme) {
        return;
    }
    const auto* level = SongCore::API::Loading::GetLevelByLevelID(static_cast<std::string>(setup->beatmapLevel->levelID));
    if (!level) {
        return;
    }
    const std::filesystem::path folder = level->get_customLevelPath();
    playedLevel.colors = setup->colorScheme;
    playedLevel.container = container;
    playedLevel.show = std::async(std::launch::async, prepareShow,
                                  ShowRequest{.levelFolder = folder,
                                              .characteristic = nameOf(setup->beatmapKey.characteristic),
                                              .difficulty = nameOf(setup->beatmapKey.difficulty),
                                              .beatsPerMinute = setup->beatmapLevel->beatsPerMinute,
                                              .isCalm = wantsFewerEffects(setup)});
    guarded("read the level's saber", [&] { playedLevel.saber = readRecommendedSaber(readLevelFile(folder, "Info.dat")); });
}

// The song starts when the show is ready.
void startShow(UnityEngine::Transform* parent) {
    if (levelShow || !playedLevel.show.valid()) {
        return;
    }
    std::unique_ptr<PreparedShow> show = playedLevel.show.get();
    if (!show) {
        return;
    }
    levelShow = std::make_unique<LevelShow>(std::move(show), playedLevel.colors.ptr(), parent, playedLevel.container.ptr());
    hasShowFailed = false;
}

// What the show does to the game can lead back here, so one that failed is only removed before the next frame.
template <typename Work>
void withShow(const Work& work) {
    if (!levelShow || hasShowFailed) {
        return;
    }
    try {
        work(*levelShow);
    } catch (const std::exception& failure) {
        logger.error("The light show ends: {}", failure.what());
        hasShowFailed = true;
    }
}

void updateShow(float songSeconds) {
    if (levelShow && (hasShowFailed || !levelShow->isAlive())) {
        levelShow.reset();
    }
    withShow([&](LevelShow& show) { show.update(songSeconds); });
}

Triple rgbOf(const UnityEngine::Color& color) {
    return {color.r, color.g, color.b};
}

SaberColors colorsOfLevel(GlobalNamespace::SaberModelController* controller) {
    return {
        .left = rgbOf(controller->_colorManager->ColorForSaberType(SaberType::SaberA)),
        .right = rgbOf(controller->_colorManager->ColorForSaberType(SaberType::SaberB)),
    };
}

// The trail stays the game's.
void hideGameSaber(GlobalNamespace::SaberModelController* controller) {
    UnityW<GlobalNamespace::SaberTrail> trail = controller->_saberTrail;
    UnityEngine::Renderer* trailRenderer = nullptr;
    if (trail && trail->_trailRenderer) {
        trailRenderer = trail->_trailRenderer->_meshRenderer;
    }
    for (UnityEngine::Renderer* renderer : controller->GetComponentsInChildren<UnityEngine::Renderer*>(true)) {
        if (renderer != trailRenderer) {
            renderer->set_enabled(false);
        }
    }
}

void colorTrail(GlobalNamespace::SaberModelController* controller, GlobalNamespace::Saber* saber, const Triple& color) {
    if (UnityW<GlobalNamespace::SaberTrail> trail = controller->_saberTrail) {
        const UnityEngine::Color tint{color[0], color[1], color[2], trail->_color.a};
        trail->Setup(tint, saber->get_movementDataForVisualEffects()->i___GlobalNamespace__IBladeMovementData(), saber->get_saberType());
    }
}

void showSaber(GlobalNamespace::SaberModelController* controller, GlobalNamespace::Saber* saber) {
    const SaberShelf shelf(paths::saberDirectory);
    const SaberSettings settings = shelf.settings();
    const std::optional<SaberMesh> mesh = shelf.mesh(settings.saber, playedLevel.saber);
    if (!mesh) {
        return;
    }
    hideGameSaber(controller);
    SaberColors colors = settings.colors.value_or(colorsOfLevel(controller));
    if (saber->get_saberType() == SaberType::SaberB) {
        std::swap(colors.left, colors.right);
    }
    const std::optional<GlowLook> glow = glowOf(controller);
    HeldSaber held{.saber = saber, .model = SaberModel(*mesh, controller->get_transform(), glow)};
    if (glow) {
        held.model.setLayer(glow->layer);
    }
    held.model.setColors(colors.left, colors.right);
    held.model.follow();
    if (settings.colors) {
        colorTrail(controller, saber, colors.left);
    }
    std::erase_if(heldSabers, [](const HeldSaber& other) { return !other.model.isAlive(); });
    heldSabers.push_back(std::move(held));
}

void followSaber(GlobalNamespace::Saber* saber) {
    for (HeldSaber& held : heldSabers) {
        if (held.saber.unsafe_ptr() == saber && held.model.isAlive()) {
            held.model.follow();
        }
    }
}

MAKE_HOOK_MATCH(installGameplayHook, &GlobalNamespace::GameplayCoreInstaller::InstallBindings, void,
                GlobalNamespace::GameplayCoreInstaller* self) {
    guarded("read the level's decoration", [&] { prepareLevel(self->_sceneSetupData, self->get_Container()); });
    installGameplayHook(self);
}

MAKE_HOOK_MATCH(startDecorationHook, &GlobalNamespace::AudioTimeSyncController::StartSong, void,
                GlobalNamespace::AudioTimeSyncController* self, float startTimeOffset) {
    guarded("show the level's light show", [&] { startShow(self->get_transform()); });
    updateShow(startTimeOffset);
    startDecorationHook(self, startTimeOffset);
}

MAKE_HOOK_MATCH(updateSongHook, &GlobalNamespace::AudioTimeSyncController::Update, void, GlobalNamespace::AudioTimeSyncController* self) {
    updateSongHook(self);
    updateShow(self->get_songTime());
}

MAKE_HOOK_MATCH(endSongHook, &GlobalNamespace::AudioTimeSyncController::OnDestroy, void, GlobalNamespace::AudioTimeSyncController* self) {
    levelShow.reset();
    endSongHook(self);
}

MAKE_HOOK_MATCH(updateLightsHook, &GlobalNamespace::LightWithIdManager::LateUpdate, void, GlobalNamespace::LightWithIdManager* self) {
    withShow([&](LevelShow& show) { show.light(self); });
    updateLightsHook(self);
}

MAKE_HOOK_MATCH(updateRingsHook, &GlobalNamespace::TrackLaneRingsManager::LateUpdate, void, GlobalNamespace::TrackLaneRingsManager* self) {
    updateRingsHook(self);
    withShow([](LevelShow& show) { show.followRings(); });
}

MAKE_HOOK_MATCH(refreshBoxHook, &GlobalNamespace::ParametricBoxController::Refresh, void, GlobalNamespace::ParametricBoxController* self) {
    refreshBoxHook(self);
    withShow([&](LevelShow& show) { show.followBox(self); });
}

MAKE_HOOK_MATCH(initSaberHook, &GlobalNamespace::SaberModelController::Init, void, GlobalNamespace::SaberModelController* self,
                UnityEngine::Transform* parent, GlobalNamespace::Saber* saber, UnityEngine::Color trailTintColor, StringW modelName) {
    initSaberHook(self, parent, saber, trailTintColor, modelName);
    guarded("show the saber", [&] { showSaber(self, saber); });
}

MAKE_HOOK_MATCH(updateSaberHook, &GlobalNamespace::Saber::ManualUpdate, void, GlobalNamespace::Saber* self) {
    updateSaberHook(self);
    followSaber(self);
}

}

void installDecoration() {
    INSTALL_HOOK(logger, installGameplayHook);
    INSTALL_HOOK(logger, startDecorationHook);
    INSTALL_HOOK(logger, updateSongHook);
    INSTALL_HOOK(logger, endSongHook);
    INSTALL_HOOK(logger, updateLightsHook);
    INSTALL_HOOK(logger, updateRingsHook);
    INSTALL_HOOK(logger, refreshBoxHook);
    INSTALL_HOOK(logger, initSaberHook);
    INSTALL_HOOK(logger, updateSaberHook);
}

}
