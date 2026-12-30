#include "main.hpp"

#include "accessibility_controls.hpp"
#include "accessible_run.hpp"
#include "background_work.hpp"
#include "ghost_stage.hpp"
#include "importer.hpp"
#include "level_decoration.hpp"
#include "menu.hpp"
#include "menu_sabers.hpp"
#include "paths.hpp"
#include "play_recorder.hpp"

#include "beatsaber-hook/shared/api.hpp"
#include "beatsaber-hook/shared/hooking.hpp"
#include "bsml/shared/BSML.hpp"
#include "scotland2/shared/modloader.h"

#include "GlobalNamespace/AudioTimeSyncController.hpp"
#include "GlobalNamespace/LevelSelectionNavigationController.hpp"
#include "GlobalNamespace/MainMenuViewController.hpp"

#include <fstream>

static modloader::ModInfo modInfo{MOD_ID, VERSION, 0};

// Every mode's level playback starts here; nothing may compete with it.
MAKE_HOOK_MATCH(startSongHook, &GlobalNamespace::AudioTimeSyncController::StartSong, void, GlobalNamespace::AudioTimeSyncController* self,
                float startTimeOffset) {
    autochart::pauseBackgroundWork();
    startSongHook(self, startTimeOffset);
}

MAKE_HOOK_MATCH(showMainMenuHook, &GlobalNamespace::MainMenuViewController::DidActivate, void,
                GlobalNamespace::MainMenuViewController* self, bool firstActivation, bool addedToHierarchy, bool screenSystemEnabling) {
    showMainMenuHook(self, firstActivation, addedToHierarchy, screenSystemEnabling);
    autochart::Importer::instance().rescan();
    autochart::resumeBackgroundWork();
    autochart::showMenuSabers();
}

// The level list comes back after a played level.
MAKE_HOOK_MATCH(showLevelSelectionHook, &GlobalNamespace::LevelSelectionNavigationController::DidActivate, void,
                GlobalNamespace::LevelSelectionNavigationController* self, bool firstActivation, bool addedToHierarchy,
                bool screenSystemEnabling) {
    showLevelSelectionHook(self, firstActivation, addedToHierarchy, screenSystemEnabling);
    autochart::resumeBackgroundWork();
}

static void createDataDirectories() {
    std::error_code failure;
    std::filesystem::create_directories(autochart::paths::songDirectory, failure);
    if (failure) {
        logger.error("Cannot create {}: {}", autochart::paths::songDirectory.string(), failure.message());
        return;
    }
    std::filesystem::create_directories(autochart::paths::accountSongDirectory, failure);
    // Keeps the headset's media apps from indexing the mod's files.
    std::ofstream(autochart::paths::dataDirectory / ".nomedia");
}

extern "C" __attribute__((visibility("default"))) void setup(CModInfo* info) noexcept {
    *info = modInfo.to_c();
    Paper::Logger::RegisterFileContextId(MOD_ID);
    logger.info("AutoChart {} set up", VERSION);
}

extern "C" __attribute__((visibility("default"))) void late_load() noexcept {
    i2c::functions::initialize();
    createDataDirectories();
    BSML::Init();
    autochart::registerMenu();
    INSTALL_HOOK(logger, startSongHook);
    INSTALL_HOOK(logger, showMainMenuHook);
    INSTALL_HOOK(logger, showLevelSelectionHook);
    autochart::installDecoration();
    autochart::installPlayRecorder();
    autochart::installAccessibleRuns();
    autochart::registerAccessibilityTab();
    autochart::installGhostStage();
    logger.info("AutoChart loaded; songs are read from {}", autochart::paths::songDirectory.string());
}
