#include "autochart/account_site.hpp"
#include "autochart/level_charts.hpp"
#include "autochart/level_run.hpp"
#include "autochart/workout.hpp"
#include "testing.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <set>

using namespace autochart;

namespace {

const std::filesystem::path root = "build/test-work/workout";
const std::string site = "https://site.example";

// Songs of 2 to 4 minutes, each with three difficulties.
std::vector<WorkoutLevel> shelf(int count) {
    std::vector<WorkoutLevel> levels;
    for (int index = 0; index < count; index++) {
        const double shift = 0.1 * (index % 7);
        levels.push_back({.song = "song " + std::to_string(index),
                          .seconds = 120.0 + 13 * (index % 10),
                          .charts = {{Difficulty::Normal, 2.0 + shift, std::nullopt},
                                     {Difficulty::Hard, 3.1 + shift, std::nullopt},
                                     {Difficulty::Expert, 4.4 + shift, std::nullopt}}});
    }
    return levels;
}

WorkoutWish wish(int minutes, unsigned seed = 0) {
    return {.minutes = minutes, .toughness = Toughness::Steady, .player = {.notesPerSecond = 3.6}, .seed = seed};
}

double averageEffort(const WorkoutPlan& plan, WorkoutPhase phase) {
    double sum = 0;
    int count = 0;
    for (const PlannedLevel& planned : plan.levels) {
        if (planned.phase == phase) {
            sum += planned.effort;
            count++;
        }
    }
    CHECK(count > 0);
    return sum / count;
}

void checkPlan(const std::vector<WorkoutLevel>& levels, const WorkoutPlan& plan, int minutes) {
    CHECK(!plan.levels.empty());
    std::set<std::string> songs;
    double seconds = 0;
    for (std::size_t index = 0; index < plan.levels.size(); index++) {
        const PlannedLevel& planned = plan.levels[index];
        CHECK(songs.insert(levels[planned.level].song).second);
        seconds += levels[planned.level].seconds + workoutBreakSeconds;
        CHECK(index == 0 || std::abs(planned.effort - plan.levels[index - 1].effort) <= 3.6 * 0.35 + 1e-9);
        CHECK(planned.effort <= 3.6 * 1.25);
    }
    CHECK(std::abs(seconds - plan.seconds) < 1e-6);
    CHECK(std::abs(seconds - minutes * 60) <= workoutLeewaySeconds);
}

RunEntry entry(const std::string& title) {
    return {.title = title, .note = "", .folder = title, .difficulty = Difficulty::Hard, .download = std::nullopt};
}

LevelRun runOf(int count) {
    std::vector<RunEntry> entries;
    for (int index = 0; index < count; index++) {
        entries.push_back(entry(std::string(1, static_cast<char>('a' + index))));
    }
    LevelRun run;
    run.start(entries);
    return run;
}

void startNext(LevelRun& run) {
    CHECK(run.tick(runBreakSeconds));
    run.levelStarted();
    CHECK(run.state() == RunState::Playing);
}

void write(const std::filesystem::path& file, const std::string& content) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file) << content;
}

std::filesystem::path levelFolder(const std::string& name, const std::string& info) {
    const std::filesystem::path folder = root / name;
    std::filesystem::remove_all(folder);
    write(folder / "Info.dat", info);
    write(folder / "song.egg", "made up");
    return folder;
}

class SuggestionSite : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        asked = request.url;
        if (status == 200) {
            receive(std::as_bytes(std::span(content)), static_cast<std::int64_t>(content.size()));
        }
        return status;
    }

    std::string content;
    std::string asked;
    int status = 200;
};

std::string suggestionJson(const std::string& characteristic, const std::string& difficulty) {
    return R"({"kind": "comfortable", "characteristic": ")" + characteristic + R"(", "difficulty": ")" + difficulty +
           R"(", "stars": 4.5, "level": {"id": "a", "version": 1, "title": "Made up", "songName": "s", "songAuthorName": "Nobody",
        "songLicence": "", "mapper": "Mia", "durationSeconds": 60,
        "difficulties": [{"characteristic": "Standard", "name": "Hard", "notes": 10, "notesPerSecond": 3}],
        "upvotes": 0, "downvotes": 0, "downloads": 0, "coverUrl": "", "archiveUrl": ")" +
           site + R"(/api/files/a.zip", "archiveBytes": 1, "archiveSha256": "00"}})";
}

}

TEST(workoutsOfEveryLengthKeepTimeAndNeverRepeat) {
    const std::vector<WorkoutLevel> levels = shelf(40);
    for (int minutes = fewestWorkoutMinutes; minutes <= mostWorkoutMinutes; minutes += 5) {
        for (unsigned seed = 0; seed < 3; seed++) {
            checkPlan(levels, planWorkout(levels, wish(minutes, seed)), minutes);
        }
    }
}

TEST(workoutsWarmUpPushAndCoolDown) {
    const std::vector<WorkoutLevel> levels = shelf(40);
    const WorkoutPlan plan = planWorkout(levels, wish(30));
    CHECK(plan.levels.front().phase == WorkoutPhase::WarmUp);
    CHECK(plan.levels.back().phase == WorkoutPhase::CoolDown);
    const double push = averageEffort(plan, WorkoutPhase::Push);
    CHECK(averageEffort(plan, WorkoutPhase::WarmUp) < push);
    CHECK(averageEffort(plan, WorkoutPhase::Recovery) < push);
    CHECK(averageEffort(plan, WorkoutPhase::CoolDown) < push);
}

TEST(tougherWorkoutsAreHarderAndAnotherSeedMixesAnew) {
    const std::vector<WorkoutLevel> levels = shelf(40);
    WorkoutWish tough = wish(30);
    tough.toughness = Toughness::Tough;
    WorkoutWish relaxed = wish(30);
    relaxed.toughness = Toughness::Relaxed;
    CHECK(averageEffort(planWorkout(levels, tough), WorkoutPhase::Push) > averageEffort(planWorkout(levels, relaxed), WorkoutPhase::Push));
    const auto picked = [&](unsigned seed) {
        std::vector<std::size_t> picks;
        for (const PlannedLevel& planned : planWorkout(levels, wish(30, seed)).levels) {
            picks.push_back(planned.level);
        }
        return picks;
    };
    CHECK(picked(1) == picked(1));
    CHECK(picked(1) != picked(2));
}

TEST(tooFewLevelsAreSaidInsteadOfRepeating) {
    const std::vector<WorkoutLevel> levels = shelf(3);
    const WorkoutPlan plan = planWorkout(levels, wish(60));
    CHECK(plan.levels.empty());
    CHECK(plan.longestSeconds > 0 && plan.longestSeconds < 600);
    CHECK(planText(plan, wish(60)).starts_with("Too few levels"));
}

TEST(twoLevelsOfOneSongCountOnce) {
    std::vector<WorkoutLevel> levels = shelf(12);
    for (WorkoutLevel& level : levels) {
        level.song = "the same";
    }
    CHECK(planWorkout(levels, wish(10)).levels.empty());
}

TEST(levelsOutOfReachAreNotPlanned) {
    CHECK(planWorkout({}, wish(20)).levels.empty());
    std::vector<WorkoutLevel> levels = shelf(20);
    for (WorkoutLevel& level : levels) {
        level.charts = {{Difficulty::ExpertPlus, 9, std::nullopt}};
    }
    const WorkoutPlan plan = planWorkout(levels, wish(20));
    CHECK(plan.levels.empty() && plan.longestSeconds == 0);
    CHECK(planText(plan, wish(20)).starts_with("None of your levels fits"));
}

TEST(theSitesStarsCountOnceEnoughLevelsHaveThem) {
    std::vector<WorkoutLevel> levels = shelf(30);
    for (std::size_t index = 0; index < 5; index++) {
        for (WorkoutChart& chart : levels[index].charts) {
            chart.stars = chart.notesPerSecond * 2;
        }
    }
    WorkoutWish starred = wish(20);
    starred.player = {.notesPerSecond = 1.8, .stars = 9};
    WorkoutWish plain = wish(20);
    plain.player = {.notesPerSecond = 1.8};
    CHECK(planWorkout(levels, plain).levels.empty() || averageEffort(planWorkout(levels, starred), WorkoutPhase::Push) >
                                                           averageEffort(planWorkout(levels, plain), WorkoutPhase::Push) + 1);
    CHECK(!planWorkout(levels, starred).levels.empty());
}

TEST(aRunGoesFromLevelToLevelToItsSummary) {
    LevelRun run = runOf(2);
    CHECK(run.state() == RunState::Countdown && run.secondsLeft() == 15);
    CHECK(!run.tick(1) && run.secondsLeft() == 14);
    startNext(run);
    run.levelEnded({.end = LevelEnd::Cleared, .seconds = 100, .notesHit = 200, .longestCombo = 50});
    CHECK(run.state() == RunState::Countdown && run.entry()->title == "b");
    startNext(run);
    run.levelEnded({.end = LevelEnd::Failed, .seconds = 80, .notesHit = 30, .longestCombo = 10});
    CHECK(run.state() == RunState::Finished && !run.entry());
    CHECK(summaryText(run.summary()) == "1 of 2 levels cleared, 3 min, 230 notes");
    CHECK(bestMomentText(run.summary()) == "Best moment: 50 notes in a row in a");
    run.close();
    CHECK(!run.isActive());
}

TEST(quittingALevelWaitsForThePlayer) {
    LevelRun run = runOf(3);
    startNext(run);
    run.levelEnded({.end = LevelEnd::Quit, .seconds = 20});
    CHECK(run.state() == RunState::Paused && run.position() == 1);
    CHECK(!run.tick(1000));
    run.skip();
    CHECK(run.state() == RunState::Paused && run.position() == 2);
    run.resume();
    startNext(run);
    run.levelEnded({.end = LevelEnd::Quit, .seconds = 20});
    CHECK(run.state() == RunState::Finished);
    CHECK(summaryText(run.summary()) == "0 of 2 levels cleared, 1 min, 0 notes");
}

TEST(aRunWithNothingPlayedSaysSo) {
    LevelRun run = runOf(1);
    run.skip();
    CHECK(run.state() == RunState::Finished);
    CHECK(summaryText(run.summary()) == "No level was played");
}

TEST(missingAndLostLevelsNeverStopARun) {
    LevelRun run = runOf(3);
    CHECK(run.tick(runBreakSeconds));
    const int attempt = run.attempt();
    run.levelUnavailable("its files are missing");
    CHECK(run.attempt() != attempt);
    CHECK(run.state() == RunState::Countdown && run.notice() == "Skipped a: its files are missing");
    startNext(run);
    run.levelLost();
    CHECK(run.state() == RunState::Paused && run.position() == 2);
    run.resume();
    CHECK(run.tick(runBreakSeconds));
    run.levelUnavailable("no connection");
    CHECK(run.state() == RunState::Finished);
}

TEST(pauseSkipAndStopGiveUpAPreparation) {
    LevelRun run = runOf(2);
    CHECK(run.tick(runBreakSeconds));
    int attempt = run.attempt();
    run.pause();
    CHECK(run.state() == RunState::Paused && run.attempt() != attempt);
    run.levelStarted();
    CHECK(run.state() == RunState::Paused);
    run.resume();
    CHECK(run.tick(runBreakSeconds));
    attempt = run.attempt();
    run.skip();
    CHECK(run.state() == RunState::Countdown && run.attempt() != attempt && run.position() == 1);
    run.stop();
    CHECK(run.state() == RunState::Idle);
}

TEST(stoppingAfterAPlayedLevelShowsTheSummary) {
    LevelRun run = runOf(2);
    startNext(run);
    run.levelEnded({.end = LevelEnd::Cleared, .seconds = 90, .notesHit = 10, .longestCombo = 0});
    run.stop();
    CHECK(run.state() == RunState::Finished);
    CHECK(summaryText(run.summary()) == "1 of 1 level cleared, 2 min, 10 notes");
    CHECK(bestMomentText(run.summary()).empty());
}

TEST(startableDifficultiesAreReadFromBothFormats) {
    const std::filesystem::path older = levelFolder("older", R"({"_songFilename": "song.egg", "_difficultyBeatmapSets": [
        {"_beatmapCharacteristicName": "Standard", "_difficultyBeatmaps": [
            {"_difficulty": "Expert", "_beatmapFilename": "Expert.dat"},
            {"_difficulty": "Easy", "_beatmapFilename": "Easy.dat"},
            {"_difficulty": "Hard", "_beatmapFilename": "Gone.dat"},
            {"_difficulty": "Normal", "_beatmapFilename": "Easy.dat", "_customData": {"_requirements": ["Noodle Extensions"]}}]},
        {"_beatmapCharacteristicName": "OneSaber", "_difficultyBeatmaps": [
            {"_difficulty": "ExpertPlus", "_beatmapFilename": "Easy.dat"}]}]})");
    write(older / "Expert.dat", R"({"colorNotes": [{}, {}, {}], "bombNotes": [{}]})");
    write(older / "Easy.dat", R"({"_notes": [{"_type": 0}, {"_type": 1}, {"_type": 3}]})");
    const std::vector<LevelChart> charts = readLevelCharts(older);
    CHECK(charts.size() == 2);
    CHECK(charts[0].difficulty == Difficulty::Easy && charts[0].noteCount == 2);
    CHECK(charts[1].difficulty == Difficulty::Expert && charts[1].noteCount == 3);
    CHECK(canStartChart(older, Difficulty::Easy) && !canStartChart(older, Difficulty::Hard));
    CHECK(levelCoverFile(older).empty());

    const std::filesystem::path newer = levelFolder("newer", R"({"version": "4.0.0", "audio": {"songFilename": "song.egg"},
        "difficultyBeatmaps": [{"characteristic": "Standard", "difficulty": "Hard", "beatmapDataFilename": "Hard.dat"}]})");
    write(newer / "Hard.dat", R"({"colorNotes": [{}]})");
    CHECK(canStartChart(newer, Difficulty::Hard));
    std::filesystem::remove(newer / "song.egg");
    CHECK(readLevelCharts(newer).empty());
}

TEST(anInfoFileInLowerCaseIsFoundToo) {
    const std::filesystem::path folder = levelFolder("lowerCase", "");
    std::filesystem::rename(folder / "Info.dat", folder / "info.dat");
    write(folder / "info.dat", R"({"_songFilename": "song.egg", "_difficultyBeatmapSets": [{"_beatmapCharacteristicName": "Standard",
        "_difficultyBeatmaps": [{"_difficulty": "Hard", "_beatmapFilename": "Hard.dat"}]}]})");
    write(folder / "Hard.dat", R"({"_notes": [{"_type": 0}]})");
    CHECK(canStartChart(folder, Difficulty::Hard));
}

TEST(damagedLevelsCannotBeStarted) {
    CHECK(readLevelCharts(root / "nowhere").empty());
    CHECK(readLevelCharts(levelFolder("broken", "<html>")).empty());
    CHECK(readLevelCharts(levelFolder("strange", R"({"_songFilename": 3, "_difficultyBeatmapSets": [1, "x"]})")).empty());
}

TEST(suggestionsAreReadFromTheSitesAnswer) {
    SuggestionSite client;
    client.content = R"({"enabled": true, "stars": 4.2, "playsNeeded": 0, "suggestions": [)" + suggestionJson("Standard", "Hard") + "," +
                     suggestionJson("OneSaber", "Hard") + "," + suggestionJson("Standard", "Expert") + "]}";
    const auto suggestions = AccountSite(client, site).suggestions("secret", CancellationToken());
    CHECK(client.asked == site + "/api/v1/headset/suggestions");
    CHECK(suggestions && suggestions->stars == 4.2 && suggestions->charts.size() == 1);
    CHECK(suggestions->charts.front().difficulty == Difficulty::Hard && suggestions->charts.front().stars == 4.5);
}

TEST(aSiteWithoutSuggestionsIsNoFailure) {
    SuggestionSite client;
    AccountSite account(client, site);
    client.content = R"({"enabled": false, "playsNeeded": 0, "suggestions": []})";
    CHECK(!account.suggestions("secret", CancellationToken()));
    client.status = 404;
    CHECK(!account.suggestions("secret", CancellationToken()));
    client.status = 200;
    client.content = "{}";
    CHECK_THROWS(account.suggestions("secret", CancellationToken()), UserError);
}
