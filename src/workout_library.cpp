#include "workout_library.hpp"

#include "account.hpp"
#include "autochart/errors.hpp"
#include "community_library.hpp"
#include "importer.hpp"
#include "main.hpp"
#include "storage.hpp"

#include "bsml/shared/BSML/MainThreadScheduler.hpp"
#include "songcore/shared/SongCore.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <memory>

namespace autochart {
namespace {

CommunityLibrary& library() {
    return CommunityLibrary::instance();
}

std::string lowerCase(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char character) { return static_cast<char>(std::tolower(character)); });
    return text;
}

std::string songKey(const std::string& name, const std::string& author) {
    return lowerCase(name) + "\n" + lowerCase(author);
}

// The game counts no scores for work in progress.
bool isWorkInProgress(const std::filesystem::path& folder) {
    const auto roots = SongCore::API::Loading::GetRootCustomWIPLevelPaths();
    return std::ranges::find(roots, folder.parent_path()) != roots.end();
}

std::optional<Suggestions> readSuggestions(AccountSite& site, const std::string& token, bool& isUnlinked,
                                           const CancellationToken& cancellation) {
    if (token.empty()) {
        return std::nullopt;
    }
    try {
        return site.suggestions(token, cancellation);
    } catch (const AccountUnlinked&) {
        isUnlinked = true;
    } catch (const UserError& failure) {
        logger.info("No suggestions: {}", failure.what());
    }
    return std::nullopt;
}

}

WorkoutLibrary& WorkoutLibrary::instance() {
    static WorkoutLibrary workoutLibrary;
    return workoutLibrary;
}

std::vector<WorkoutLibrary::InstalledFolder> WorkoutLibrary::installedFolders() {
    std::vector<InstalledFolder> folders;
    for (auto* level : SongCore::API::Loading::GetAllLevels()) {
        const std::filesystem::path folder(std::string(level->get_customLevelPath()));
        if (isWorkInProgress(folder)) {
            continue;
        }
        const auto name = static_cast<std::string>(level->songName);
        const auto author = static_cast<std::string>(level->songAuthorName);
        std::error_code failure;
        const auto changed = std::filesystem::last_write_time(folder, failure);
        folders.push_back({songKey(name, author), name, folder, level->songDuration, changed});
    }
    return folders;
}

void WorkoutLibrary::look() {
    if (looking) {
        return;
    }
    looking = true;
    if (SongCore::API::Loading::AreSongsRefreshing()) {
        BSML::MainThreadScheduler::ScheduleUntil([] { return !SongCore::API::Loading::AreSongsRefreshing(); }, [this] { lookAgain(); });
        return;
    }
    const std::vector<InstalledFolder> folders = installedFolders();
    std::vector<ChartKey> unread;
    for (const InstalledFolder& installed : folders) {
        const ChartKey key{installed.folder, installed.changed};
        if (!chartCache.contains(key)) {
            unread.push_back(key);
        }
    }
    const std::string token = Account::instance().token();
    const auto found = std::make_shared<Found>();
    looker.start(
        [this, token, unread, found](const CancellationToken& cancellation, const ProgressCallback&) {
            found->suggestions = readSuggestions(site, token, found->isUnlinked, cancellation);
            for (const ChartKey& key : unread) {
                cancellation.throwIfCancelled();
                found->charts[key] = readLevelCharts(key.first);
            }
            return std::string();
        },
        [this, token, folders, found](JobOutcome outcome, const std::string&) { finishLooking(token, folders, *found, outcome); });
}

// Unless looking was given up meanwhile.
void WorkoutLibrary::lookAgain() {
    if (!looking) {
        return;
    }
    looking = false;
    look();
}

void WorkoutLibrary::cancel() {
    looking = false;
    looker.cancel();
}

void WorkoutLibrary::finishLooking(const std::string& token, const std::vector<InstalledFolder>& folders, const Found& found,
                                   JobOutcome outcome) {
    if (found.isUnlinked) {
        Account::instance().endLink(token);
    }
    // Looking may have been asked for again while the cancelled job still ran.
    if (outcome == JobOutcome::Cancelled) {
        lookAgain();
        return;
    }
    looking = false;
    looked = true;
    chartCache.insert(found.charts.begin(), found.charts.end());
    candidates.clear();
    siteStars.reset();
    for (const InstalledFolder& installed : folders) {
        addInstalled(installed);
    }
    if (found.suggestions && token == Account::instance().token()) {
        siteStars = found.suggestions->stars;
        std::ranges::for_each(found.suggestions->charts, [this](const SuggestedChart& suggested) { addSuggestion(suggested); });
    }
    logger.info("A workout can use {} levels", candidates.size());
    replan();
}

void WorkoutLibrary::addInstalled(const InstalledFolder& installed) {
    Candidate candidate{.song = installed.song, .title = installed.title, .folder = installed.folder, .seconds = installed.seconds};
    for (const LevelChart& chart : chartCache[{installed.folder, installed.changed}]) {
        const double notesPerSecond = chart.noteCount / std::max(1.0, installed.seconds);
        candidate.charts.push_back({chart.difficulty, notesPerSecond, std::nullopt});
        candidate.difficulties.push_back(chart.difficulty);
    }
    if (!candidate.charts.empty()) {
        candidates.push_back(std::move(candidate));
    }
}

void WorkoutLibrary::setStars(std::vector<WorkoutChart>& charts, const SuggestedChart& suggested) {
    const auto chart = std::ranges::find(charts, suggested.difficulty, &WorkoutChart::difficulty);
    if (chart != charts.end()) {
        chart->stars = suggested.stars;
    }
}

// A level that is on the headset already only gets the site's stars.
void WorkoutLibrary::addSuggestion(const SuggestedChart& suggested) {
    const CommunityLevel& level = suggested.level;
    const std::filesystem::path folder = library().levelFolder(level);
    const auto installed = std::ranges::find(candidates, folder, &Candidate::folder);
    if (installed != candidates.end()) {
        setStars(installed->charts, suggested);
        return;
    }
    const auto listed = std::ranges::find(level.difficulties, suggested.difficulty, &CommunityDifficulty::difficulty);
    if (library().isInstalled(level) || !hasFreeStorage(library().levelsFolder()) || listed == level.difficulties.end()) {
        return;
    }
    candidates.push_back({.song = songKey(level.title, level.artist),
                          .title = level.title,
                          .folder = folder,
                          .seconds = level.durationSeconds,
                          .charts = {{suggested.difficulty, listed->notesPerSecond, suggested.stars}},
                          .download = level,
                          .difficulties = {suggested.difficulty}});
}

void WorkoutLibrary::addMinutes(int change) {
    wish.minutes = std::clamp(wish.minutes + change, fewestWorkoutMinutes, mostWorkoutMinutes);
    replan();
}

void WorkoutLibrary::setToughness(Toughness toughness) {
    wish.toughness = toughness;
    replan();
}

std::vector<std::string_view> WorkoutLibrary::levelNames() const {
    std::vector<std::string_view> names{"Easy", "Normal", "Hard", "Expert", "Expert+"};
    if (siteStars) {
        names.insert(names.begin(), "For you");
    }
    return names;
}

// Without a named one the site's stars stand for it, else the difficulty of generated levels.
std::optional<Difficulty> WorkoutLibrary::chosenLevel() const {
    if (namedLevel) {
        return namedLevel;
    }
    if (siteStars) {
        return std::nullopt;
    }
    return Importer::instance().chosenSettings().difficulty;
}

int WorkoutLibrary::levelChoice() const {
    const std::optional<Difficulty> level = chosenLevel();
    if (!level) {
        return 0;
    }
    int choice = static_cast<int>(*level);
    if (siteStars) {
        choice++;
    }
    return choice;
}

void WorkoutLibrary::setLevelChoice(int choice) {
    if (siteStars) {
        choice--;
    }
    namedLevel.reset();
    if (choice >= 0) {
        namedLevel = allDifficulties.at(choice);
    }
    replan();
}

void WorkoutLibrary::shuffle() {
    wish.seed++;
    replan();
}

void WorkoutLibrary::replan() {
    const Difficulty usual = chosenLevel().value_or(Importer::instance().chosenSettings().difficulty);
    wish.player = {.notesPerSecond = usualNotesPerSecond(usual), .stars = std::nullopt};
    if (!chosenLevel()) {
        wish.player.stars = siteStars;
    }
    std::vector<WorkoutLevel> levels;
    std::ranges::transform(candidates, std::back_inserter(levels),
                           [](const Candidate& candidate) { return WorkoutLevel{candidate.song, candidate.seconds, candidate.charts}; });
    planned = planWorkout(levels, wish);
    if (onChanged) {
        onChanged();
    }
}

std::string WorkoutLibrary::statusText() const {
    if (looking || !looked) {
        return "Looking at your levels";
    }
    return planText(planned, wish);
}

std::vector<RunEntry> WorkoutLibrary::entries() const {
    std::vector<RunEntry> entries;
    for (const PlannedLevel& step : planned.levels) {
        const Candidate& candidate = candidates.at(step.level);
        const Difficulty difficulty = candidate.difficulties.at(step.chart);
        entries.push_back({.title = candidate.title,
                           .note = phaseName(step.phase),
                           .folder = candidate.folder,
                           .difficulty = difficulty,
                           .download = candidate.download});
    }
    return entries;
}

}
