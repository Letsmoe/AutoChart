#include "importer.hpp"

#include "autochart/chart_seed.hpp"
#include "autochart/density.hpp"
#include "autochart/generation.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/song_library.hpp"
#include "cover_art.hpp"
#include "decoded_songs.hpp"
#include "level_player.hpp"
#include "main.hpp"
#include "menu.hpp"
#include "paths.hpp"
#include "storage.hpp"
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
// Android's "severe": from here on it slows the headset down noticeably.
constexpr int hotThermalStatus = 3;
constexpr float coolDownSeconds = 60;
constexpr Difficulty defaultDifficulty = Difficulty::Normal;

double secondsSince(std::chrono::steady_clock::time_point started) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
}

// Returns how many notes the level has.
std::size_t importSong(const std::filesystem::path& song, const LevelSettings& settings, const std::filesystem::path& levelFolder,
                       const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    const std::filesystem::path temporaryDirectory = paths::emptyTemporaryDirectory();
    reportProgress("Loading the model", 0);
    const std::unique_ptr<ChartModel> model = loadChartModel({paths::modelDirectory, true, threadCount});
    const std::filesystem::path cover = prepareCover(song, temporaryDirectory);
    const GenerationRequest request{
        .songPath = song,
        .charts = {.difficulties = {settings.difficulty},
                   .extras = settings.extras,
                   .seed = seedLike(levelFolder.parent_path(), song, settings),
                   .densities = sameDensity({settings.difficulty}, settings.instantsPerSecond)},
        .levelFolder = temporaryDirectory / "level",
        .coverPath = cover,
        .coverPixels = coverPixels(cover),
        .stage = settings.stage,
    };
    PreparedDecoder decoder;
    const GenerationResult result = generateLevel(request, decoder, *model, FixedTempoFitter(), cancellation, reportProgress);
    cancellation.throwIfCancelled();

    const std::filesystem::path level = publishLevel(request.levelFolder, levelFolder.parent_path(), levelFolder.filename().string());
    const ModelTimings& timings = result.timings.model;
    logger.info(
        "Wrote {} with {} notes on {} in {:.1f} s (decode {:.2f}, resample {:.2f}, mel {:.2f}, encoder {:.2f}, "
        "decoder {:.2f}, extras {:.2f}, lights {:.2f}, write {:.2f}; song file {:.2f} alongside)",
        level.string(), result.noteCount, stageName(result.stage), result.timings.totalSeconds, result.timings.decodeSeconds,
        timings.resampleSeconds, timings.melSeconds, timings.encoderSeconds, timings.decoderSeconds, timings.extrasSeconds,
        timings.lightsSeconds, result.timings.writeSeconds, result.timings.audioEncodeSeconds);
    return result.noteCount;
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

std::optional<double> savedDensity() {
    double density = 0;
    if (std::ifstream(paths::densitySetting) >> density) {
        return std::clamp(density, minDensity, maxDensity);
    }
    return std::nullopt;
}

LevelSettings savedSettings() {
    return LevelSettings{
        .difficulty = savedDifficulty(),
        .instantsPerSecond = savedDensity(),
        .extras = switchesWithout(savedLine(paths::withoutSetting)),
        .stage = stageNamed(savedLine(paths::stageSetting)),
    };
}

void saveSettings(const LevelSettings& settings) {
    std::ofstream(paths::difficultySetting) << difficultyName(settings.difficulty);
    std::ofstream densityFile(paths::densitySetting);
    if (settings.instantsPerSecond) {
        densityFile << *settings.instantsPerSecond;
    }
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

Difficulty Importer::difficulty(const ImportEntry& entry) const {
    if (entry.accountLevel) {
        return closestDifficulty(entry.accountLevel->difficulties, difficulty());
    }
    return difficulty();
}

void Importer::rescan() {
    findAccountLevels();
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
    isChoosing = false;
    // The time until the queue goes on is not the generator's.
    requestedAt.reset();
    JobRunner::instance().cancel();
}

void Importer::loadAddedLevel() {
    hasUnloadedLevels = true;
    loadWhileInMenu();
}

void Importer::importNow(const std::filesystem::path& song) {
    isChoosing = false;
    queue.request(song);
    requestedAt = Clock::now();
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
    isChoosing = true;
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

bool Importer::isGenerating(const std::filesystem::path& song) const {
    if (song == loadingSong || isAwaited(song)) {
        return true;
    }
    return std::ranges::any_of(queue.entries(),
                               [&](const ImportEntry& entry) { return entry.song == song && entry.state == ImportState::Importing; });
}

double Importer::generatingSeconds(const std::filesystem::path& song) const {
    if (song == loadingSong) {
        return secondsSince(loadingSongStartedAt);
    }
    if (isAwaited(song)) {
        return secondsSince(*requestedAt);
    }
    return secondsSince(startedAt);
}

std::optional<GenerationSummary> Importer::summary(const std::filesystem::path& song) const {
    const auto found = summaries.find(queue.levelFolder(song));
    if (found == summaries.end()) {
        return std::nullopt;
    }
    return found->second;
}

// Whether the player asked for the song and nothing keeps it from being made.
bool Importer::isAwaited(const std::filesystem::path& song) const {
    return requestedAt && !storageIsLow && queue.isRequested(song);
}

std::string Importer::obstacle() const {
    if (storageIsLow) {
        return "Free up storage first: less than 1 GB is left";
    }
    if (isCoolingDown) {
        return "The queue rests while the headset is hot";
    }
    return "";
}

void Importer::continueQueue() {
    if (isPaused || JobRunner::instance().status().isRunning) {
        return;
    }
    const std::optional<std::filesystem::path> song = queue.next();
    if (!song || (isChoosing && !queue.isRequested(*song))) {
        return;
    }
    if (findObstacle(queue.isRequested(*song))) {
        logger.warn("Not importing: {}", obstacle());
        notify();
        return;
    }
    logger.info("Importing {} into {}", song->string(), queue.levelFolder(*song).filename().string());
    isSkipping = false;
    startedAt = Clock::now();
    if (isAwaited(*song)) {
        startedAt = *requestedAt;
    }
    queue.started(*song);
    const auto level =
        std::make_shared<FinishedLevel>(FinishedLevel{.song = *song, .folder = queue.levelFolder(*song), .started = startedAt});
    JobRunner::instance().start(
        [level, settings = queue.settings()](const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
            level->noteCount = importSong(level->song, settings, level->folder, cancellation, reportProgress);
            return std::string("Loading the level");
        },
        [this, level](JobOutcome outcome, const std::string& text) { finish(*level, outcome, text); });
    notify();
}

// The level is ready once the game has loaded it.
void Importer::awaitLoading(const FinishedLevel& level) {
    loadingSong = level.song;
    loadingSongStartedAt = level.started;
    BSML::MainThreadScheduler::ScheduleUntil([] { return !SongCore::API::Loading::AreSongsRefreshing(); },
                                             [this, level] {
                                                 summaries[level.folder] = {secondsSince(level.started), level.noteCount};
                                                 logger.info("{} was ready after {:.1f} s", level.song.string(),
                                                             secondsSince(level.started));
                                                 if (loadingSong == level.song) {
                                                     loadingSong.clear();
                                                 }
                                                 notify();
                                             });
}

void Importer::findNewSongs() {
    queue.setSongs(findSongs(paths::songFolders()));
    logger.info("Found {} songs", queue.entries().size());
}

void Importer::findAccountLevels() {
    queue.setAccountLevels(accountLevels(paths::siteDirectory, levelsRoot, importedLevelNames(paths::importJournal)));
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

void Importer::finish(const FinishedLevel& level, JobOutcome outcome, const std::string& text) {
    if (outcome != JobOutcome::Cancelled || isSkipping) {
        stopWaitingFor(level.song);
    }
    applyOutcome(level.song, outcome, text);
    queue.setSettings(wantedSettings);
    loadWhileInMenu();
    if (outcome == JobOutcome::Succeeded) {
        awaitLoading(level);
    }
    notify();
    continueQueue();
}

void Importer::stopWaitingFor(const std::filesystem::path& song) {
    if (queue.isRequested(song)) {
        requestedAt.reset();
    }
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
        queue.failed(song, "Cancelled. Generate it whenever you like");
        return;
    }
    queue.interrupted(song);
}

// A refresh while the player browses levels would move their selection.
void Importer::loadWhileInMenu() {
    if (isMenuOpen() || isMainMenuOpen()) {
        loadFinishedLevels();
    }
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
