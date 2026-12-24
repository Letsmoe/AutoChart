#include "importer.hpp"

#include "autochart/chart_seed.hpp"
#include "autochart/generation.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/song_library.hpp"
#include "cover_art.hpp"
#include "level_player.hpp"
#include "main.hpp"
#include "media_decoder.hpp"
#include "menu.hpp"
#include "paths.hpp"
#include "thermal_status.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "bsml/shared/Helpers/getters.hpp"
#include "songcore/shared/SongCore.hpp"

#include "GlobalNamespace/MainFlowCoordinator.hpp"
#include "GlobalNamespace/MainMenuViewController.hpp"

#include <algorithm>
#include <fstream>

namespace autochart {
namespace {

// More threads barely make one difficulty faster, and the game needs its cores.
constexpr int threadCount = 2;
constexpr std::uintmax_t minFreeBytes = 1'000'000'000;
// Android's "severe": from here on it slows the headset down noticeably.
constexpr int hotThermalStatus = 3;
constexpr float coolDownSeconds = 60;
constexpr Difficulty defaultDifficulty = Difficulty::Normal;

std::string importSong(const std::filesystem::path& song, const LevelSettings& settings, const std::filesystem::path& levelFolder,
                       const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    const std::filesystem::path temporaryDirectory = paths::emptyTemporaryDirectory();
    reportProgress("Loading the model", 0);
    const std::unique_ptr<ChartModel> model = loadChartModel({paths::modelDirectory, true, threadCount});
    const std::filesystem::path cover = prepareCover(song, temporaryDirectory);
    const GenerationRequest request{
        .songPath = song,
        .charts = {.difficulties = {settings.difficulty},
                   .extras = settings.extras,
                   .seed = seedLike(levelFolder.parent_path(), song, settings.difficulty)},
        .levelFolder = temporaryDirectory / "level",
        .coverPath = cover,
        .coverPixels = coverPixels(cover),
        .stage = settings.stage,
    };
    MediaDecoder decoder;
    const GenerationResult result = generateLevel(request, decoder, *model, FixedTempoFitter(), cancellation, reportProgress);
    cancellation.throwIfCancelled();

    const std::filesystem::path level = publishLevel(request.levelFolder, levelFolder.parent_path(), levelFolder.filename().string());
    const ModelTimings& timings = result.timings.model;
    logger.info(
        "Wrote {} with {} notes on {} in {:.1f} s (decode {:.2f}, resample {:.2f}, mel {:.2f}, encoder {:.2f}, "
        "decoder {:.2f}, extras {:.2f}, lights {:.2f}, write {:.2f})",
        level.string(), result.noteCount, stageName(result.stage), result.timings.totalSeconds, result.timings.decodeSeconds,
        timings.resampleSeconds, timings.melSeconds, timings.encoderSeconds, timings.decoderSeconds, timings.extrasSeconds,
        timings.lightsSeconds, result.timings.writeSeconds);
    return "Imported.";
}

Difficulty savedDifficulty() {
    std::string name;
    std::ifstream(paths::difficultySetting) >> name;
    const auto saved = std::find_if(allDifficulties.begin(), allDifficulties.end(),
                                    [&](Difficulty difficulty) { return difficultyName(difficulty) == name; });
    if (saved == allDifficulties.end()) {
        return defaultDifficulty;
    }
    return *saved;
}

// Empty if the setting was never saved.
std::string savedLine(const std::filesystem::path& setting) {
    std::string line;
    std::getline(std::ifstream(setting), line);
    return line;
}

LevelSettings savedSettings() {
    return LevelSettings{
        .difficulty = savedDifficulty(),
        .extras = switchesWithout(savedLine(paths::withoutSetting)),
        .stage = stageNamed(savedLine(paths::stageSetting)),
    };
}

void saveSettings(const LevelSettings& settings) {
    std::ofstream(paths::difficultySetting) << difficultyName(settings.difficulty);
    std::ofstream(paths::withoutSetting) << switchedOff(settings.extras);
    std::ofstream stageFile(paths::stageSetting);
    if (settings.stage) {
        stageFile << stageName(*settings.stage);
    }
}

bool isMainMenuOpen() {
    auto* mainFlow = BSML::Helpers::GetMainFlowCoordinator();
    return mainFlow && mainFlow->_mainMenuViewController && mainFlow->_mainMenuViewController->get_isActiveAndEnabled();
}

bool hasFreeStorage(const std::filesystem::path& folder) {
    std::error_code failure;
    const std::filesystem::space_info space = std::filesystem::space(folder, failure);
    return failure || space.available >= minFreeBytes;
}

bool isHeadsetHot() {
    const int status = thermalStatus().value_or(0);
    logger.info("Thermal status: {}", status);
    return status >= hotThermalStatus;
}

}

Importer& Importer::instance() {
    static Importer importer;
    return importer;
}

Importer::Importer()
    : levelsRoot(SongCore::API::Loading::GetPreferredCustomLevelPath()),
      queue(levelsRoot, paths::importJournal, savedSettings()),
      wantedSettings(queue.settings()) {}

void Importer::rescan() {
    findNewSongs();
    loadFinishedLevels();
    notify();
}

void Importer::resume() {
    isPaused = false;
    continueQueue();
}

void Importer::pause() {
    isPaused = true;
    JobRunner::instance().cancel();
}

void Importer::addSong(const std::filesystem::path& song) {
    findNewSongs();
    queue.request(song);
    notify();
    continueQueue();
}

void Importer::importNow(const std::filesystem::path& song) {
    queue.request(song);
    // The running import goes back to waiting and the requested one follows.
    JobRunner::instance().cancel();
    notify();
    continueQueue();
}

void Importer::skipCurrent() {
    isSkipping = true;
    JobRunner::instance().cancel();
}

void Importer::setSettings(const LevelSettings& settings) {
    wantedSettings = settings;
    saveSettings(settings);
    if (isImporting()) {
        JobRunner::instance().cancel();
        return;
    }
    queue.setSettings(settings);
    notify();
    continueQueue();
}

bool Importer::isImporting() const {
    return std::ranges::any_of(queue.entries(), [](const ImportEntry& entry) { return entry.state == ImportState::Importing; });
}

std::string Importer::obstacle() const {
    if (storageIsLow) {
        return "Free up storage to import: less than 1 GB is left";
    }
    if (isCoolingDown) {
        return "Paused while the headset is hot. Import now still works";
    }
    return "";
}

void Importer::continueQueue() {
    if (isPaused || JobRunner::instance().status().isRunning) {
        return;
    }
    const std::optional<std::filesystem::path> song = queue.next();
    if (!song) {
        return;
    }
    if (findObstacle(queue.isRequested(*song))) {
        logger.warn("Not importing: {}", obstacle());
        notify();
        return;
    }
    logger.info("Importing {} into {}", song->string(), queue.levelFolder(*song).filename().string());
    isSkipping = false;
    queue.started(*song);
    JobRunner::instance().start(
        [song = *song, settings = queue.settings(), folder = queue.levelFolder(*song)](const CancellationToken& cancellation,
                                                                                       const ProgressCallback& reportProgress) {
            return importSong(song, settings, folder, cancellation, reportProgress);
        },
        [this, song = *song](JobOutcome outcome, const std::string& text) { finish(song, outcome, text); });
    notify();
}

void Importer::findNewSongs() {
    queue.setSongs(findSongs({paths::songDirectory, paths::musicDirectory}));
    logger.info("Found {} songs", queue.entries().size());
}

bool Importer::findObstacle(bool isRequested) {
    storageIsLow = !hasFreeStorage(levelsRoot);
    if (storageIsLow) {
        return true;
    }
    // A single song hardly adds heat, and the player is waiting for it.
    if (isRequested) {
        return false;
    }
    if (!isCoolingDown && isHeadsetHot()) {
        waitToCoolDown();
    }
    return isCoolingDown;
}

void Importer::waitToCoolDown() {
    isCoolingDown = true;
    BSML::MainThreadScheduler::ScheduleAfterTime(coolDownSeconds, [this] {
        isCoolingDown = false;
        continueQueue();
    });
}

void Importer::finish(const std::filesystem::path& song, JobOutcome outcome, const std::string& text) {
    applyOutcome(song, outcome, text);
    queue.setSettings(wantedSettings);
    // A refresh while the player browses levels would move their selection.
    if (isMenuOpen() || isMainMenuOpen()) {
        loadFinishedLevels();
    }
    notify();
    continueQueue();
}

void Importer::applyOutcome(const std::filesystem::path& song, JobOutcome outcome, const std::string& text) {
    if (outcome == JobOutcome::Succeeded) {
        queue.succeeded(song);
        hasUnloadedLevels = true;
        return;
    }
    if (outcome == JobOutcome::Failed) {
        queue.failed(song, text);
        return;
    }
    if (isSkipping) {
        queue.failed(song, "Skipped until the game restarts.");
        return;
    }
    queue.interrupted(song);
}

void Importer::loadFinishedLevels() {
    if (!hasUnloadedLevels || SongCore::API::Loading::AreSongsRefreshing()) {
        return;
    }
    hasUnloadedLevels = false;
    loadNewLevels();
}

void Importer::notify() {
    if (onChanged) {
        onChanged();
    }
}

}
