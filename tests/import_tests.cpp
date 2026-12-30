#include "autochart/chart_seed.hpp"
#include "autochart/generation_text.hpp"
#include "autochart/import_queue.hpp"
#include "autochart/song_library.hpp"
#include "testing.hpp"

#include <chrono>
#include <fstream>

using namespace autochart;

namespace {

const std::filesystem::path root = "build/test-work/import";
const std::filesystem::path levels = root / "levels";
const std::filesystem::path journal = root / "imports.txt";

void addFile(const std::filesystem::path& path) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path) << "x";
}

void startEmpty() {
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(levels);
}

ImportQueue queueOf(const std::vector<std::filesystem::path>& songs) {
    ImportQueue queue(levels, journal, {.difficulty = Difficulty::Hard});
    queue.setSongs(songs);
    return queue;
}

void finishImport(ImportQueue& queue, const std::filesystem::path& song) {
    queue.started(song);
    addFile(queue.levelFolder(song) / "Info.dat");
    queue.succeeded(song);
}

}

TEST(finishedLevelsTellHowLongTheyTook) {
    CHECK(secondsText(0) == "0.0 s");
    CHECK(secondsText(12.34) == "12.3 s");
    CHECK(readyText({.seconds = 5.16, .noteCount = 639}) == "Ready in 5.2 s, 639 notes");
    CHECK(readyText({.seconds = 1, .noteCount = 1}) == "Ready in 1.0 s, 1 note");
}

TEST(songsAreFoundInAllFoldersBelow) {
    startEmpty();
    addFile(root / "Songs" / "b.mp3");
    addFile(root / "Songs" / "b.jpg");
    addFile(root / "Songs" / ".hidden.mp3");
    addFile(root / "Music" / "Album" / "a.FLAC");
    const std::vector<std::filesystem::path> songs = findSongs({root / "Songs", root / "Music", root / "missing"});
    CHECK(songs.size() == 2);
    CHECK(songs[0].filename() == "a.FLAC" && songs[1].filename() == "b.mp3");
    CHECK(findSidecarCover(songs[1]) == root / "Songs" / "b.jpg");
    CHECK(!findSidecarCover(songs[0]));
}

void writeSeed(const std::filesystem::path& level, const std::string& info, int ageSeconds) {
    std::filesystem::create_directories(level);
    std::ofstream(level / "Info.dat") << info;
    std::filesystem::last_write_time(level / "Info.dat", std::filesystem::file_time_type::clock::now() - std::chrono::seconds(ageSeconds));
}

TEST(levelsWithOtherSettingsShareTheirSeed) {
    const std::filesystem::path levels = "build/test-work/seeds";
    std::filesystem::remove_all(levels);
    const std::string song = "x/Artist - Title.mp3";
    CHECK(seedLike(levels, song, {.difficulty = Difficulty::Hard}) != seedLike(levels, song, {.difficulty = Difficulty::Hard}));

    writeSeed(levels / "AutoChart Artist - Title Hard", R"({"_customData": {"_autoChartSeed": 5}})", 60);
    writeSeed(levels / "AutoChart Artist - Title Hard on Origins", R"({"_customData": {"_autoChartSeed": 6}})", 30);
    writeSeed(levels / "AutoChart Artist - Title Hard without lights", R"({"_songName": "Title"})", 10);
    writeSeed(levels / "AutoChart Artist - Title Hard (2)", "damaged", 5);
    writeSeed(levels / "AutoChart Artist - Title Hard Rock Hard", R"({"_customData": {"_autoChartSeed": 7}})", 0);
    writeSeed(levels / "AutoChart Artist - Title Expert", R"({"_customData": {"_autoChartSeed": 8}})", 0);
    CHECK(seedLike(levels, song, {.difficulty = Difficulty::Hard}) == 6);
    CHECK(seedLike(levels, song, {.difficulty = Difficulty::Expert}) == 8);
    std::filesystem::remove_all(levels / "AutoChart Artist - Title Hard on Origins");
    CHECK(seedLike(levels, song, {.difficulty = Difficulty::Hard}) == 5);
}

TEST(levelFolderNamesTellSongsApart) {
    const LevelSettings hard{.difficulty = Difficulty::Hard};
    const LevelSettings withoutBombs{.difficulty = Difficulty::Hard, .extras = {.bombs = false, .walls = false}};
    CHECK(levelFolderName("x/Artist - Title.mp3", hard) == "AutoChart Artist - Title Hard");
    CHECK(levelFolderName("x/Artist - Title.mp3", withoutBombs) == "AutoChart Artist - Title Hard without bombs walls");
    const LevelSettings onOrigins{.difficulty = Difficulty::Hard, .stage = Stage::Origins};
    CHECK(levelFolderName("x/Artist - Title.mp3", onOrigins) == "AutoChart Artist - Title Hard on Origins");
    const LevelSettings withoutLights{.difficulty = Difficulty::Hard, .extras = {.lights = false}};
    CHECK(levelFolderName("x/Artist - Title.mp3", withoutLights) == "AutoChart Artist - Title Hard without lights");
    CHECK(levelFolderName("What?.mp3", hard) != levelFolderName("What.mp3", hard));
    CHECK(levelFolderName(std::string(80, 'a') + "1.mp3", hard) != levelFolderName(std::string(80, 'a') + "2.mp3", hard));
}

TEST(aDensityHasLevelsAndSeedsOfItsOwn) {
    const LevelSettings hard{.difficulty = Difficulty::Hard};
    const LevelSettings denser{.difficulty = Difficulty::Hard, .instantsPerSecond = 2.5};
    const LevelSettings withoutBombs{.difficulty = Difficulty::Hard, .instantsPerSecond = 2.5, .extras = {.bombs = false}};
    CHECK(levelFolderName("x/Artist - Title.mp3", denser) == "AutoChart Artist - Title Hard 2.5");
    CHECK(levelFolderName("x/Artist - Title.mp3", withoutBombs) == "AutoChart Artist - Title Hard 2.5 without bombs");

    startEmpty();
    ImportQueue queue = queueOf({"a.mp3"});
    queue.setSettings(hard);
    finishImport(queue, "a.mp3");
    queue.setSettings(denser);
    CHECK(queue.entries()[0].state == ImportState::Waiting);
}

TEST(searchFindsWordsInAnyOrderAndCase) {
    const std::filesystem::path song = "Music/Mark Ronson - Uptown Funk.mp3";
    CHECK(matchesSearch(song, ""));
    CHECK(matchesSearch(song, " funk MARK "));
    CHECK(!matchesSearch(song, "funk music"));
}

TEST(settingsHaveTheirOwnLevels) {
    startEmpty();
    ImportQueue queue = queueOf({"a.mp3", "b.mp3"});
    finishImport(queue, "a.mp3");
    queue.started("b.mp3");
    queue.failed("b.mp3", "broken");
    CHECK(!queue.next());

    const LevelSettings easy{.difficulty = Difficulty::Easy};
    const LevelSettings withoutLights{.difficulty = Difficulty::Hard, .extras = {.lights = false}};
    for (const LevelSettings& other : {easy, withoutLights}) {
        queue.setSettings(other);
        CHECK(*queue.next() == "a.mp3" && queue.entries()[1].state == ImportState::Waiting);
        finishImport(queue, "a.mp3");
        queue.setSettings({.difficulty = Difficulty::Hard});
        CHECK(queue.entries()[0].state == ImportState::Ready && *queue.next() == "b.mp3");
    }
}

TEST(songsAreImportedInOrderAndRequestedOnesFirst) {
    startEmpty();
    ImportQueue queue = queueOf({"a.mp3", "b.mp3", "c.mp3"});
    CHECK(*queue.next() == "a.mp3");
    queue.request("c.mp3");
    CHECK(*queue.next() == "c.mp3");
    CHECK(queue.isRequested("c.mp3") && !queue.isRequested("a.mp3"));
    finishImport(queue, "c.mp3");
    finishImport(queue, "a.mp3");
    queue.started("b.mp3");
    CHECK(!queue.next());
    queue.interrupted("b.mp3");
    CHECK(*queue.next() == "b.mp3");
    queue.failed("b.mp3", "broken");
    CHECK(!queue.next());
    queue.setSongs({"a.mp3", "b.mp3", "c.mp3"});
    CHECK(queue.entries()[1].state == ImportState::Failed && queue.entries()[1].failure == "broken");
}

TEST(aRequestIsForOneLevelOnly) {
    startEmpty();
    ImportQueue queue = queueOf({"a.mp3"});
    queue.request("a.mp3");
    queue.started("a.mp3");
    queue.interrupted("a.mp3");
    CHECK(queue.isRequested("a.mp3"));
    finishImport(queue, "a.mp3");
    queue.setSettings({.difficulty = Difficulty::Easy});
    CHECK(*queue.next() == "a.mp3" && !queue.isRequested("a.mp3"));
    queue.request("a.mp3");
    queue.started("a.mp3");
    queue.failed("a.mp3", "broken");
    CHECK(!queue.isRequested("a.mp3"));
}

TEST(deletedLevelsStayDeletedUntilRequested) {
    startEmpty();
    ImportQueue queue = queueOf({"a.mp3"});
    finishImport(queue, "a.mp3");
    std::filesystem::remove_all(queue.levelFolder("a.mp3"));

    ImportQueue restarted = queueOf({"a.mp3"});
    CHECK(restarted.entries()[0].state == ImportState::Removed);
    CHECK(!restarted.next());
    restarted.request("a.mp3");
    CHECK(*restarted.next() == "a.mp3");
    CHECK(*queueOf({"a.mp3"}).next() == "a.mp3");
}

TEST(songsThatCloseTheGameTwiceAreNotRetried) {
    startEmpty();
    queueOf({"a.mp3"}).started("a.mp3");
    CHECK(queueOf({"a.mp3"}).next());
    queueOf({"a.mp3"}).started("a.mp3");
    ImportQueue restarted = queueOf({"a.mp3"});
    CHECK(restarted.entries()[0].state == ImportState::Failed);
    restarted.request("a.mp3");
    CHECK(restarted.next());
}

TEST(rescanningKeepsTheRunningImport) {
    startEmpty();
    ImportQueue queue = queueOf({"a.mp3"});
    queue.started("a.mp3");
    queue.interrupted("a.mp3");
    queue.started("a.mp3");
    queue.setSongs({"a.mp3", "b.mp3"});
    CHECK(queue.entries()[0].state == ImportState::Importing);
    CHECK(*queue.next() == "b.mp3");
}
