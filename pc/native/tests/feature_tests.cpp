#include "autochart/path_text.hpp"
#include "autochart_accessible.h"
#include "autochart_ghost.h"
#include "autochart_picture.h"
#include "autochart_run.h"
#include "library_client.hpp"
#include "testing.hpp"

#include <algorithm>
#include <array>
#include <filesystem>

namespace fs = std::filesystem;
using client::Json;

namespace {

const fs::path root = "build/pc/test-work/features";

Json ask(const std::string& kind, const Json& request) {
    return Json::parse(client::takenText(autochart_ask(kind.c_str(), request.dump().c_str(), nullptr)));
}

struct OpenRun {
    OpenRun() = default;
    OpenRun(const OpenRun&) = delete;
    ~OpenRun() {
        autochart_run_close(run);
    }

    Json send(const Json& command) const {
        return Json::parse(client::takenText(autochart_run_send(run, command.dump().c_str(), nullptr)));
    }

    AutoChartRunStanding tick(double seconds) const {
        AutoChartRunStanding standing{};
        autochart_run_tick(run, seconds, &standing);
        return standing;
    }

    AutoChartRun* run = autochart_run_open();
};

struct OpenDownloads {
    OpenDownloads() {
        const Json request{{"levelsFolder", autochart::utf8Text(root / "Levels")},
                           {"versions", autochart::utf8Text(root / "versions.txt")}};
        downloads = autochart_downloads_open(request.dump().c_str(), nullptr);
    }
    OpenDownloads(const OpenDownloads&) = delete;
    ~OpenDownloads() {
        autochart_downloads_close(downloads);
    }

    Json send(const Json& command) const {
        return Json::parse(client::takenText(autochart_downloads_send(downloads, command.dump().c_str(), nullptr)));
    }

    AutoChartDownloads* downloads = nullptr;
};

Json levelContent(const std::string& id) {
    const Json difficulty{{"name", "Hard"}, {"notes", "10 notes"}, {"notesPerSecond", 1}};
    return {{"id", id},
            {"version", 1},
            {"title", "Level " + id},
            {"artist", ""},
            {"mapper", "Mia"},
            {"seconds", 60},
            {"difficulties", Json::array({difficulty})},
            {"coverUrl", ""},
            {"archiveUrl", "https://site.example/api/files/1.zip"},
            {"archiveSha256", "00"}};
}

AutoChartLevelObject noteAt(double seconds, int hand, int column) {
    return {.seconds = seconds, .beat = seconds * 2, .kind = AUTOCHART_OBJECT_NOTE, .hand = hand, .column = column, .direction = 1};
}

std::vector<AutoChartAdaptedObject> adapted(const std::string& options, const std::vector<AutoChartLevelObject>& objects) {
    std::vector<AutoChartAdaptedObject> answers(objects.size());
    const std::string request = Json{{"options", options}, {"difficulty", "Hard"}}.dump();
    char* error = nullptr;
    const int hasWorked =
        autochart_level_adapt(request.c_str(), objects.data(), static_cast<int64_t>(objects.size()), answers.data(), &error);
    CHECK(client::takenText(error).empty() && hasWorked == 1);
    return answers;
}

}

TEST(aLevelForOneHandOnlyHoldsItsNotes) {
    const auto answers = adapted("left", {noteAt(1, 0, 1), noteAt(2, 1, 2), noteAt(3, 0, 1), noteAt(4, 1, 2)});
    for (const AutoChartAdaptedObject& answer : answers) {
        CHECK(answer.isKept == 0 || answer.hand == 0);
    }
    CHECK(std::ranges::any_of(answers, [](const auto& answer) { return answer.isKept == 1; }));
}

TEST(aLevelWithoutCrouchingOnlyLosesItsLowWalls) {
    const AutoChartLevelObject lowWall{
        .seconds = 2, .beat = 4, .endSeconds = 3, .kind = AUTOCHART_OBJECT_WALL, .column = 0, .row = 2, .width = 4, .height = 3};
    const auto answers = adapted("standing", {noteAt(1, 0, 1), lowWall});
    CHECK(answers[0].isKept == 1 && answers[0].isChanged == 0);
    CHECK(answers[1].isKept == 0);
}

TEST(aLevelIsNotChangedOnAWrongRequest) {
    char* error = nullptr;
    CHECK(autochart_level_adapt("{}", nullptr, 0, nullptr, &error) == 0);
    CHECK(!client::takenText(error).empty());
    CHECK(autochart_level_adapt("{}", nullptr, 5, nullptr, nullptr) == 0);
}

TEST(aRunPlaysItsLevelsInOrder) {
    const OpenRun open;
    open.send({{"command", "start"}, {"titles", {"First", "Second"}}});
    CHECK(open.tick(5).state == AUTOCHART_RUN_COUNTDOWN && open.tick(0).secondsLeft == 10);
    CHECK(open.tick(10).state == AUTOCHART_RUN_PREPARING);
    open.send({{"command", "started"}});
    CHECK(open.tick(0).state == AUTOCHART_RUN_PLAYING);
    open.send({{"command", "ended"}, {"end", "Cleared"}, {"seconds", 60}, {"notesHit", 100}, {"longestCombo", 40}});
    CHECK(open.tick(0).position == 1 && open.tick(20).state == AUTOCHART_RUN_PREPARING);
    CHECK(!open.send({{"command", "unavailable"}, {"reason", "Its files are missing"}}).at("notice").get<std::string>().empty());
    CHECK(open.tick(0).state == AUTOCHART_RUN_FINISHED);
    const Json standing = open.send({{"command", "show"}});
    CHECK(!standing.at("summary").get<std::string>().empty() && !standing.at("bestMoment").get<std::string>().empty());
    open.send({{"command", "close"}});
    CHECK(open.tick(0).state == AUTOCHART_RUN_IDLE);
}

TEST(aRunTellsLateStartsApart) {
    const OpenRun open;
    open.send({{"command", "start"}, {"titles", Json::array({"Only"})}});
    const int attempt = open.tick(20).attempt;
    open.send({{"command", "pause"}});
    CHECK(open.tick(0).state == AUTOCHART_RUN_PAUSED && open.tick(0).attempt != attempt);
    char* error = nullptr;
    CHECK(autochart_run_send(open.run, R"({"command": "dance"})", &error) == nullptr);
    CHECK(client::takenText(error) == "A run does not know the command dance.");
}

TEST(playlistsAreDownloadedInOrder) {
    fs::remove_all(root);
    fs::create_directories(root / "Levels");
    const OpenDownloads open;
    const Json playlist{{"id", "p1"}, {"levels", {levelContent("a"), levelContent("b")}}};
    CHECK(open.send({{"command", "set"}, {"playlists", Json::array({playlist})}}).at("waiting").empty());
    CHECK(open.send({{"command", "show"}, {"isAutomatic", true}}).at("waiting").size() == 2);
    CHECK(open.send({{"command", "request"}, {"playlist", "p1"}}).at("waiting").size() == 2);
    const Json next = open.send({{"command", "next"}});
    CHECK(next.at("next").at("id") == "a" && next.at("waiting").size() == 1);
    CHECK(open.send({{"command", "stop"}, {"playlist", "p1"}}).at("waiting").empty());
    CHECK(!open.send({{"command", "next"}}).contains("next"));
}

TEST(aWorkoutIsPlanned) {
    Json levels = Json::array();
    for (int index = 0; index < 30; index++) {
        const Json chart{{"difficulty", "Hard"}, {"notes", 300 + 10 * index}};
        levels.push_back({{"song", "song " + std::to_string(index)}, {"seconds", 150}, {"charts", Json::array({chart})}});
    }
    Json request{{"levels", levels}, {"minutes", 20}, {"toughness", "Steady"}, {"usualDifficulty", "Hard"}, {"seed", 1}};
    const Json plan = ask("planWorkout", request);
    CHECK(plan.at("steps").size() > 4 && plan.at("minutes") == 20);
    CHECK(!plan.at("steps").at(0).at("phase").get<std::string>().empty());
    request["levels"] = Json::array();
    CHECK(ask("planWorkout", request).at("steps").empty() && !ask("planWorkout", request).at("text").get<std::string>().empty());
    CHECK(autochart_ask("planWorkout", "{}", nullptr) == nullptr);
    CHECK(autochart_ask("dance", "{}", nullptr) == nullptr);
}

TEST(aDareHasAVerdict) {
    Json run{{"name", "Mia"}, {"scoreToBeat", 1000}, {"isRunChanged", false}, {"isCleared", true}, {"score", 1200}};
    CHECK(ask("dareVerdict", run).at("text").get<std::string>().find("Mia") != std::string::npos);
    run["isRunChanged"] = true;
    CHECK(ask("dareVerdict", run).at("text") == "");
    run.erase("scoreToBeat");
    run["isRunChanged"] = false;
    CHECK(ask("dareVerdict", run).at("text") == "");
    CHECK(ask("downloadedText", {{"downloaded", 3}, {"total", 12}}).at("text") == "3 of 12 downloaded");
}

TEST(aPlayerIsALetterOnACircle) {
    constexpr int size = 64;
    std::vector<uint8_t> pixels(size * size * 4);
    const auto countWhite = [&](int firstRow, int lastRow) {
        int count = 0;
        for (int index = firstRow * size; index < lastRow * size; index++) {
            count += static_cast<int>(pixels[index * 4] > 250 && pixels[index * 4 + 1] > 250 && pixels[index * 4 + 2] > 250);
        }
        return count;
    };
    CHECK(autochart_player_picture('L', 0xFF102030, size, pixels.data()) == 1);
    CHECK(pixels[3] == 0);
    const std::size_t besideTheLetter = (size / 2 * size + 4) * 4;
    CHECK(pixels[besideTheLetter] == 0x10 && pixels[besideTheLetter + 2] == 0x30 && pixels[besideTheLetter + 3] == 255);
    // The foot of the L is in the bottom rows, which come first.
    CHECK(countWhite(0, size / 2) > countWhite(size / 2, size) + 20);
    CHECK(autochart_player_picture(0x1F600, 0xFF102030, size, pixels.data()) == 1);
    CHECK(autochart_player_picture('L', 0, 0, pixels.data()) == 0 && autochart_player_picture('L', 0, size, nullptr) == 0);
}

TEST(withoutARecordingThereIsNoGhost) {
    CHECK(autochart_replay_take(nullptr) == nullptr);
    CHECK(autochart_ghost_open(nullptr, 0, 0) == nullptr);
    autochart_ghost_at(nullptr, 1, nullptr);
    CHECK(autochart_ghost_height(nullptr, nullptr) == 0);
    autochart_ghost_close(nullptr);
    autochart_replay_release(nullptr);
    std::array<uint16_t, 16> text{};
    CHECK(autochart_difference_text(1234, text.data(), 16) == 5 && text[0] == '+');
}

#ifndef AUTOCHART_LOCAL_SITE
TEST(thisBuildOnlyTalksToEncryptedSites) {
    for (const char* site : {"http://localhost:4220", "http://127.0.0.1:1", "http://site.example"}) {
        const client::Ending ending = client::runJob("communitySearch", {{"query", ""}, {"page", 0}, {"site", site}});
        CHECK(ending.state == AUTOCHART_JOB_FAILED && ending.result == "The site's address is not encrypted");
    }
    const Json description = Json::parse(client::takenText(autochart_describe()));
    CHECK(description.at("site") == "autochart.dev" && description.at("siteFolderPrefix") == "");
}
#endif
