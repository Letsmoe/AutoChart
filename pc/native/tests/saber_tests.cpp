#include "autochart/path_text.hpp"
#include "autochart_saber.h"
#include "library_client.hpp"
#include "testing.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <memory>

namespace fs = std::filesystem;
using autochart::utf8Text;
using client::Json;

namespace {

const fs::path root = "build/pc/test-work/sabers";

struct Closer {
    void operator()(AutoChartSaber* saber) const {
        autochart_saber_close(saber);
    }
};

using Saber = std::unique_ptr<AutoChartSaber, Closer>;

Json send(Json request) {
    request["folder"] = utf8Text(root / "shelf");
    char* error = nullptr;
    char* answer = autochart_shelf_send(request.dump().c_str(), &error);
    CHECK(client::takenText(error).empty());
    return Json::parse(client::takenText(answer));
}

Saber open(const std::string& source, const std::string& id, const std::string& levelFolder = "") {
    Json request{{"folder", utf8Text(root / "shelf")}, {"saber", {{"source", source}, {"id", id}}}};
    if (!levelFolder.empty()) {
        request["levelFolder"] = levelFolder;
    }
    return Saber(autochart_saber_open(request.dump().c_str(), nullptr));
}

struct Layout {
    int32_t corners = 0;
    int32_t indices = 0;
};

Layout layOut(const Saber& saber, bool isGlowApart) {
    const AutoChartTextureArea whole{.x = 0, .y = 0, .width = 1, .height = 1};
    Layout layout;
    CHECK(autochart_saber_lay_out(saber.get(), &whole, 1, static_cast<int32_t>(isGlowApart), &layout.corners, &layout.indices, nullptr) ==
          1);
    return layout;
}

}

TEST(theChosenSaberIsRemembered) {
    fs::remove_all(root / "shelf");
    const Json fresh = send({{"command", "show"}});
    CHECK(fresh.at("own").size() == 7 && fresh.at("installed").empty());
    CHECK(fresh.at("saber").at("source") == "Game" && !fresh.contains("colors"));

    const Json colors{{"left", {1, 0, 0}}, {"right", {0, 0.5, 1}}};
    send({{"command", "choose"}, {"saber", {{"source", "Own"}, {"id", "helix"}}}, {"colors", colors}});
    const Json chosen = send({{"command", "show"}});
    CHECK(chosen.at("saber") == Json({{"source", "Own"}, {"id", "helix"}}));
    CHECK(chosen.at("colors").at("right").at(1) == 0.5);

    char* error = nullptr;
    CHECK(autochart_shelf_send(R"({"folder": "x", "command": "dance"})", &error) == nullptr);
    CHECK(!client::takenText(error).empty());
}

TEST(aSaberIsDrawnFromItsCorners) {
    const Saber saber = open("Own", "helix");
    CHECK(saber != nullptr && autochart_saber_texture_count(saber.get()) == 0);
    const Layout whole = layOut(saber, false);
    const Layout painted = layOut(saber, true);
    const int32_t glowing =
        autochart_saber_glow(saber.get(), 1, nullptr, nullptr, 0) + autochart_saber_glow(saber.get(), 0, nullptr, nullptr, 0);
    CHECK(glowing > 0 && painted.corners + glowing == whole.corners);

    std::vector<float> positions(static_cast<std::size_t>(painted.corners) * 3);
    std::vector<float> places(static_cast<std::size_t>(painted.corners) * 2);
    autochart_saber_corners(saber.get(), positions.data(), places.data());
    CHECK(std::ranges::any_of(positions, [](float value) { return value != 0; }));

    std::vector<uint8_t> colors(static_cast<std::size_t>(painted.corners) * 4);
    const std::array<float, 3> own{1, 0, 0};
    const std::array<float, 3> other{0, 0, 1};
    autochart_saber_colors(saber.get(), own.data(), other.data(), colors.data());
    CHECK(std::ranges::any_of(colors, [](uint8_t value) { return value != 0; }));

    std::vector<int32_t> indices(static_cast<std::size_t>(painted.indices), -1);
    const std::array<float, 3> eye{0, 0.3f, -0.4f};
    autochart_saber_sort(saber.get(), eye.data(), indices.data());
    std::ranges::sort(indices);
    CHECK(indices.front() == 0 && indices.back() < painted.corners);
}

TEST(aSaberThatIsNotThereIsTheGames) {
    CHECK(open("Game", "") == nullptr);
    CHECK(open("Site", "missing") == nullptr);
    CHECK(open("Level", "") == nullptr);
    autochart_saber_sort(nullptr, nullptr, nullptr);
    autochart_saber_close(nullptr);
}

TEST(aLevelChoosesItsSaber) {
    const fs::path level = root / "level";
    fs::create_directories(level);
    std::ofstream(level / "Info.dat") << R"({"_customData": {"_autoChartSaber": {"version": 1, "source": "own", "id": "katana"}}})";
    CHECK(open("Level", "", utf8Text(level)) != nullptr);
    std::ofstream(level / "Info.dat") << "no json";
    CHECK(open("Level", "", utf8Text(level)) == nullptr);
}
