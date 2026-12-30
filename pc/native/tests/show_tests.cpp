#include "autochart_show.h"
#include "library_client.hpp"
#include "testing.hpp"

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <vector>

namespace fs = std::filesystem;
using client::Json;
using client::takenText;

namespace {

const fs::path level = "build/pc/test-work/show level";

void writeLevel(const Json& show) {
    fs::create_directories(level);
    std::ofstream(level / "Info.dat") << R"({"_difficultyBeatmapSets": [{"_beatmapCharacteristicName": "Standard",
        "_difficultyBeatmaps": [{"_difficulty": "Hard", "_beatmapFilename": "HardStandard.dat"}]}]})";
    std::ofstream(level / "HardStandard.dat") << R"({"version": "3.3.0", "bpmEvents": []})";
    std::ofstream(level / "HardStandard.elements.dat") << show;
}

struct OpenShow {
    explicit OpenShow(const Json& elements, const Json& stage = Json::object()) {
        writeLevel(Json{{"version", 1}, {"elements", elements}, {"stage", stage}});
        show = autochart_show_open(request("Hard").c_str(), &error);
    }
    OpenShow(const OpenShow&) = delete;
    ~OpenShow() {
        autochart_show_close(show);
        autochart_text_free(error);
    }

    static std::string request(const std::string& difficulty) {
        return Json{{"levelFolder", level.string()},
                    {"characteristic", "Standard"},
                    {"difficulty", difficulty},
                    {"beatsPerMinute", 120},
                    {"isCalm", false}}
            .dump();
    }

    Json description() const {
        return Json::parse(takenText(autochart_show_describe(show, nullptr)));
    }

    // Long after the last frame, so that no light has to wait for its turn.
    AutoChartFrame at(double songSeconds) {
        clock += 10;
        AutoChartMoment moment{};
        moment.songSeconds = songSeconds;
        moment.clockSeconds = clock;
        moment.lastFrameSeconds = 0.01;
        moment.frameSeconds = 0.011;
        moment.lamps = lamps.data();
        AutoChartFrame frame{};
        CHECK(autochart_show_update(show, &moment, &frame, nullptr) == 1);
        return frame;
    }

    AutoChartShow* show = nullptr;
    char* error = nullptr;
    double clock = 0;
    std::vector<float> lamps;
};

Json ball(double z) {
    return {{"id", "ball"}, {"kind", "sphere"}, {"position", {1, 2, z}}, {"channels", {{{"light", "always"}, {"color", "#ffffff"}}}}};
}

bool has(const AutoChartTarget& target, int flags) {
    return (target.flags & flags) == flags;
}

constexpr AutoChartPose atRest{.position = {1, 2, 3}, .rotation = {0, 0, 0, 1}, .scale = {1, 1, 1}};

}

TEST(levelsWithoutAShowHaveNoneAndNoError) {
    const OpenShow open(Json::array({ball(-5)}));
    CHECK(open.show != nullptr);
    char* error = nullptr;
    CHECK(autochart_show_open(OpenShow::request("Expert").c_str(), &error) == nullptr && error == nullptr);
    fs::remove(level / "HardStandard.elements.dat");
    CHECK(autochart_show_open(OpenShow::request("Hard").c_str(), &error) == nullptr && error == nullptr);
    std::ofstream(level / "HardStandard.elements.dat") << "nonsense";
    CHECK(autochart_show_open(OpenShow::request("Hard").c_str(), &error) == nullptr);
    CHECK(!takenText(error).empty());
}

TEST(piecesArePaintedOrDrawnAsInstances) {
    OpenShow painted(Json::array({ball(-5)}));
    CHECK(painted.description()["elements"] == 1 && painted.description()["copies"] == 1);
    CHECK(autochart_show_set_stage(painted.show, R"({"hasInstances": false, "groups": []})", nullptr) == 1);
    const AutoChartFrame first = painted.at(1);
    CHECK(first.batchCount == 0 && first.indexCount > 0 && first.hasNewCorners == 1 && first.hasNewIndices == 1);
    CHECK(first.indices[0] >= 0 && first.indices[0] < first.cornerCount);
    CHECK(painted.at(1).hasNewCorners == 0);

    OpenShow drawn(Json::array({ball(-5)}));
    CHECK(autochart_show_set_stage(drawn.show, R"({"hasInstances": true, "groups": []})", nullptr) == 1);
    const AutoChartFrame frame = drawn.at(1);
    // The light itself and its haze.
    CHECK(frame.batchCount == 1 && frame.batches[0].count == 2 && frame.indexCount == 0);
    // z points the other way in the game.
    const float* matrix = frame.batches[0].matrices;
    CHECK(matrix[12] == 1 && matrix[13] == 2 && matrix[14] == 5 && matrix[15] == 1);
}

TEST(piecesHaveMeshes) {
    AutoChartMesh fine{};
    AutoChartMesh coarse{};
    CHECK(autochart_piece_mesh(8, 0, &fine) == 1 && autochart_piece_mesh(8, 1, &coarse) == 1);
    CHECK(fine.cornerCount > coarse.cornerCount && coarse.indexCount % 3 == 0 && coarse.indexCount > 0);
    CHECK(std::abs(std::hypot(fine.normals[0], fine.normals[1], fine.normals[2]) - 1) < 0.02f);
    CHECK(autochart_piece_mesh(13, 0, &fine) == 0 && autochart_piece_mesh(-1, 0, &fine) == 0 && autochart_piece_mesh(0, 2, &fine) == 0);
}

TEST(partsOfTheStageAreFoundMovedAndLit) {
    OpenShow open(Json::parse(R"([
        {"id": "ring", "kind": "stageObject", "find": "[*]Ring", "where": "end", "relit": true, "color": "#ff0000", "brightness": 0.5,
         "cues": [{"beat": 4, "position": [7, 8, -9]}, {"beat": 8, "brightness": 0}]},
        {"id": "copies", "kind": "stageObject", "find": "[*]Laser", "where": "end", "duplicates": 2}
    ])"));
    const Json parts = open.description()["stageParts"];
    CHECK(parts.size() == 3 && parts[0]["duplicates"] == false && parts[1]["duplicates"] == true && parts[2]["copy"] == 1);

    CHECK(autochart_show_add_paths(open.show, R"(["Stage.[0]Environment", "Stage.[0]Environment.[0]Ring"])", nullptr) == 1);
    CHECK(autochart_show_add_paths(open.show, R"(["Stage.[0]Environment.[1]Ring"])", nullptr) == 1);
    CHECK(Json::parse(takenText(autochart_show_find(open.show, 0, nullptr))) == Json({1, 2}));
    CHECK(Json::parse(takenText(autochart_show_find(open.show, 1, nullptr))).empty());

    const std::int32_t ring = 0;
    CHECK(autochart_show_add_target(open.show, &ring, 1, 1, &atRest, nullptr) == 0);
    const std::int32_t unknown = 9;
    char* error = nullptr;
    CHECK(autochart_show_add_target(open.show, &unknown, 1, 0, &atRest, &error) == -1 && !takenText(error).empty());

    const AutoChartTarget before = open.at(0.5).targets[0];
    CHECK(has(before, AUTOCHART_TARGET_SHOWN | AUTOCHART_TARGET_HAS_BRIGHTNESS));
    CHECK((before.flags & (AUTOCHART_TARGET_MOVES | AUTOCHART_TARGET_IS_ELSEWHERE | AUTOCHART_TARGET_HIDDEN)) == 0);
    CHECK(before.pose.position[0] == 1 && before.pose.position[2] == 3 && before.brightness > 0 && before.brightness <= 0.5f);

    const AutoChartTarget moved = open.at(2.5).targets[0];
    CHECK(has(moved, AUTOCHART_TARGET_MOVES | AUTOCHART_TARGET_IS_MOVED | AUTOCHART_TARGET_IS_ELSEWHERE));
    CHECK(moved.pose.position[0] == 7 && moved.pose.position[1] == 8 && moved.pose.position[2] == 9);
    const AutoChartTarget still = open.at(3).targets[0];
    CHECK(has(still, AUTOCHART_TARGET_IS_MOVED) && !has(still, AUTOCHART_TARGET_MOVES));
    CHECK(has(open.at(4.5).targets[0], AUTOCHART_TARGET_HIDDEN));
}

TEST(theStagesLampsReachTheShow) {
    OpenShow open(Json::parse(R"([{"id": "a", "kind": "sphere", "position": [0, 2, -5],
        "channels": [{"light": {"group": 3}, "color": "light"}]}])"));
    CHECK(open.show != nullptr);
    CHECK(autochart_show_set_stage(open.show, R"({"hasInstances": true, "groups": [{"id": 3, "lamps": 1}]})", nullptr) == 1);
    open.lamps = {0, 0, 0};
    CHECK(open.at(1).batchCount == 0);
    open.lamps = {0, 0.8f, 0};
    const AutoChartFrame lit = open.at(1);
    CHECK(lit.batchCount > 0 && lit.batches[0].colors[1] > lit.batches[0].colors[0]);
}
