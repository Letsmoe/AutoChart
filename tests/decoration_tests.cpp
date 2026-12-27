// Sabers, and what else levels say about their decoration. The light shows have files of their own.
#include "autochart/errors.hpp"
#include "autochart/sha256.hpp"
#include "decoration/recommended_saber.hpp"
#include "decoration/saber_drawing.hpp"
#include "decoration/saber_glow.hpp"
#include "decoration/saber_shelf.hpp"
#include "decoration/site_sabers.hpp"
#include "decoration/tempo_map.hpp"
#include "testing.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <numeric>

using namespace autochart;
using Json = nlohmann::json;

namespace {

const std::filesystem::path root = "build/test-work/decoration";
using File = std::vector<unsigned char>;

template <typename Number>
void append(File& file, Number number) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(&number);
    file.insert(file.end(), bytes, bytes + sizeof(Number));
}

// A saber with one square that has a texture, and one that shines.
File smallSaber() {
    File file;
    for (const std::uint32_t number : {0x42534341U, 1U, 0U, 4U, 12U, 2U, 1U, 0U}) {
        append(file, number);
    }
    for (const std::uint32_t part : {0U, 1U}) {
        append(file, std::array<std::uint8_t, 8>{static_cast<std::uint8_t>(part * 2), static_cast<std::uint8_t>(part * 255), 0, 0, 255, 0,
                                                 51, 0});
        append(file, std::array<std::uint32_t, 2>{part * 6, 6});
        append(file, std::array<float, 4>{0.5f, 0.5f, 0, 0});
    }
    append(file, std::array<std::uint32_t, 2>{32 + 64 + 8 + 4 * 32 + 24, 4});
    for (const auto& [x, y] : {std::pair{0.0f, 0.0f}, {0.1f, 0.0f}, {0.1f, 1.0f}, {0.0f, 1.0f}}) {
        append(file, std::array<float, 8>{x, y, 0, 0, 0, 1, x * 10 + 2, y - 1});
    }
    for (const std::uint16_t index : {0, 1, 2, 0, 2, 3, 0, 1, 2, 0, 2, 3}) {
        append(file, index);
    }
    append(file, 0x474e5089U);
    const auto size = static_cast<std::uint32_t>(file.size());
    std::memcpy(file.data() + 8, &size, sizeof(size));
    return file;
}

// Answers with fixed contents by URL, else with 404.
class FixedSite : public HttpClient {
public:
    int send(const HttpRequest& request, const BodyReceiver& receive, const CancellationToken&) override {
        const auto found = contents.find(request.url);
        if (found == contents.end()) {
            return 404;
        }
        receive(std::as_bytes(std::span(found->second)), static_cast<std::int64_t>(found->second.size()));
        return 200;
    }

    std::map<std::string, std::string> contents;
};

SaberShelf emptyShelf(const std::string& name) {
    std::filesystem::remove_all(root / name);
    return SaberShelf(root / name);
}

}

TEST(levelsWithoutARecommendedSaberHaveNone) {
    for (const char* info : {"{}", R"({"_customData": {}})", R"({"_customData": {"_editors": 1}})"}) {
        CHECK(!readRecommendedSaber(info));
    }
}

TEST(theRecommendedSaberIsRead) {
    const auto infoWith = [](const std::string& source, const std::string& id) {
        return Json{{"_customData", {{"_autoChartSaber", {{"version", 1}, {"source", source}, {"id", id}}}}}}.dump();
    };
    const std::optional<RecommendedSaber> saber = readRecommendedSaber(infoWith("published", "abc1"));
    CHECK(saber && !saber->isOwn && saber->id == "abc1");
    CHECK_THROWS(readRecommendedSaber(infoWith("own", "../x")), UserError);
    CHECK_THROWS(readRecommendedSaber(infoWith("elsewhere", "x")), UserError);
    CHECK_THROWS(readRecommendedSaber("no json"), UserError);
}

TEST(cuesFollowTheTempoChangesOfTheDifficulty) {
    const Json difficulty =
        Json::parse(R"({"version": "3.3.0", "bpmEvents": [{"b": 2, "m": 90}, {"b": 7.5, "m": 240}, {"b": 16, "m": 131.5}]})");
    const TempoMap tempo(174, readTempoChanges(difficulty.dump()));
    // Seconds, beats and tempo as the site has them.
    const std::vector<std::array<double, 3>> places{
        {0, 0, 174},          {0.4, 1.16, 174},    {0.9, 2.315517, 90},    {3, 5.465517, 90},
        {4.6, 8.474713, 240}, {6, 14.074713, 240}, {8.2, 19.76677, 131.5}, {60, 133.295103, 131.5}};
    for (const auto& [seconds, beat, beatsPerMinute] : places) {
        CHECK(std::abs(tempo.beat(seconds) - beat) < 0.002);
        CHECK(std::abs(tempo.beatsPerMinuteAt(beat) - beatsPerMinute) < 0.002);
    }
    const std::vector<TempoChange> old = readTempoChanges(R"({"_events": [{"_time": 4, "_type": 100, "_floatValue": 90}, {"_type": 1}]})");
    CHECK(old.size() == 1 && old.front().beat == 4 && old.front().beatsPerMinute == 90);
    CHECK(readTempoChanges("{}").empty());
    CHECK_THROWS(readTempoChanges("no json"), UserError);
    // Whatever stands there, time goes on.
    const TempoMap odd(-3, {{.beat = 8, .beatsPerMinute = 0}, {.beat = -2, .beatsPerMinute = 1e9}});
    CHECK(odd.beat(10) == 20);
}

TEST(theFileOfThePlayedDifficultyIsFound) {
    const auto entry = [](const std::string& difficulty, const std::string& file) {
        return Json{{"_difficulty", difficulty}, {"_beatmapFilename", file}};
    };
    const std::string info =
        Json{{"_difficultyBeatmapSets",
              {{{"_beatmapCharacteristicName", "OneSaber"}, {"_difficultyBeatmaps", std::vector{entry("Hard", "one.dat")}}},
               {{"_beatmapCharacteristicName", "Standard"},
                {"_difficultyBeatmaps", std::vector{entry("Easy", "easy.dat"), entry("Hard", "hard.dat")}}}}}}
            .dump();
    CHECK(difficultyFile(info, "Standard", "Easy") == "easy.dat");
    CHECK(difficultyFile(info, "OneSaber", "Hard") == "one.dat");
    // Each difficulty has a show of its own, so another one's file is of no use.
    CHECK(difficultyFile(info, "Lawless", "Hard").empty());
    CHECK(difficultyFile("{}", "Standard", "Hard").empty());
    const std::string outside =
        Json{{"_difficultyBeatmapSets", std::vector{Json{{"_beatmapCharacteristicName", "Standard"},
                                                         {"_difficultyBeatmaps", std::vector{entry("Hard", "../../secret.dat")}}}}}}
            .dump();
    CHECK(difficultyFile(outside, "Standard", "Hard").empty());
}

TEST(everyOwnSaberCanBeDrawn) {
    const SaberShelf shelf = emptyShelf("own");
    for (const OwnSaber& design : ownSabers) {
        const std::optional<SaberMesh> mesh = shelf.mesh({SaberSource::Own, std::string(design.id)}, std::nullopt);
        CHECK(mesh && mesh->textures.empty());
        SaberDrawing drawing(*mesh, {{}});
        CHECK(drawing.colors({1, 0, 0}, {0, 0, 1}).size() == drawing.positions().size());
        CHECK(drawing.colors({1, 0, 0}, {0, 0, 1}) != drawing.colors({0, 1, 0}, {0, 0, 1}));
        // The blade points along the game's z.
        const Triple tip = std::ranges::max(drawing.positions(), {}, [](const Triple& place) { return place[2]; });
        CHECK(tip[2] > 0.8f && tip[2] < 1.5f);
    }
}

TEST(whatShinesIsSplitFromWhatIsPainted) {
    const SaberShelf shelf = emptyShelf("glow");
    for (const OwnSaber& design : ownSabers) {
        const SaberMesh mesh = *shelf.mesh({SaberSource::Own, std::string(design.id)}, std::nullopt);
        const std::size_t shining = glowShape(mesh, SaberRole::Glow).positions.size();
        const std::size_t other = glowShape(mesh, SaberRole::Other).positions.size();
        const std::size_t painted = SaberDrawing(withoutGlow(mesh), {{}}).positions().size();
        CHECK(shining > 0 && painted > 0);
        CHECK(shining + other + painted == SaberDrawing(mesh, {{}}).positions().size());
    }
}

// For a hand that holds the blade forward.
TEST(theKatanasEdgePointsDown) {
    const SaberMesh mesh = *emptyShelf("katana").mesh({SaberSource::Own, "katana"}, std::nullopt);
    std::vector<Triple> blade = glowShape(mesh, SaberRole::Glow).positions;
    std::erase_if(blade, [](const Triple& place) { return place[2] < 0.5f || place[2] > 0.95f; });
    CHECK(!blade.empty());
    CHECK(std::ranges::all_of(blade, [](const Triple& place) { return place[1] < 0 && std::abs(place[0]) < 0.01f; }));
}

TEST(theFrontOfWhatShinesIsOutside) {
    const std::vector<SaberCorner> corners{{{0, 0, 0}, {0, 0, 1}, {}}, {{1, 0, 0}, {0, 0, 1}, {}}, {{0, 1, 0}, {0, 0, 1}, {}}};
    const SaberPart part{.role = SaberRole::Glow, .indexCount = 3};
    const GlowShape one = glowShape({.corners = corners, .indices = {0, 1, 2}, .parts = {part}, .textures = {}}, SaberRole::Glow);
    const GlowShape reversed = glowShape({.corners = corners, .indices = {0, 2, 1}, .parts = {part}, .textures = {}}, SaberRole::Glow);
    // The file's y is the game's z, and there the normal points along y.
    const std::vector<Triple> expected{{0, 0, 0}, {0, 0, 1}, {1, 0, 0}};
    CHECK(one.positions == expected && reversed.positions == expected);
    CHECK(one.normals[0] == (Triple{0, 1, 0}));
}

TEST(trianglesAreSortedFromBackToFront) {
    const std::optional<SaberMesh> mesh = emptyShelf("sorted").mesh({SaberSource::Own, "halo"}, std::nullopt);
    SaberDrawing drawing(*mesh, {{}});
    std::vector<std::int32_t> sorted(drawing.indexCount());
    const Triple eye{0.1f, 0.4f, -0.5f};
    drawing.sortTriangles(eye, sorted);
    const auto distance = [&](std::size_t triangle) {
        Triple middle{};
        for (std::size_t corner = 0; corner < 9; corner++) {
            const auto index = static_cast<std::size_t>(sorted[triangle * 3 + corner / 3]);
            middle.at(corner % 3) += drawing.positions()[index].at(corner % 3) / 3;
        }
        return std::hypot(middle[0] - eye[0], middle[1] - eye[1], middle[2] - eye[2]);
    };
    for (std::size_t triangle = 1; triangle < sorted.size() / 3; triangle++) {
        CHECK(distance(triangle) < distance(triangle - 1) + 0.002f);
    }
    std::vector<std::int32_t> expected(sorted.size());
    std::iota(expected.begin(), expected.end(), 0);
    std::ranges::sort(sorted);
    CHECK(sorted == expected);
}

TEST(texturesOfASaberAreTakenFromTheirArea) {
    const SaberMesh mesh = readSaber(smallSaber());
    CHECK(mesh.parts.size() == 2 && mesh.parts[0].texture == 0 && !mesh.parts[1].texture && mesh.parts[1].role == SaberRole::Glow);
    CHECK(mesh.textures.size() == 1 && mesh.textures[0].size() == 4);
    const SaberDrawing drawing(mesh, {{0.5f, 0, 0.5f, 0.5f}, {0.25f, 0.25f, 0, 0}});
    // The first corner is at the texture's top left corner, two repetitions to the right.
    CHECK(drawing.texturePlaces()[0] == (std::array<float, 2>{0.5f, 0.5f}));
    CHECK(drawing.texturePlaces()[2] == (std::array<float, 2>{1, 0}));
    CHECK(drawing.texturePlaces()[6] == (std::array<float, 2>{0.25f, 0.25f}));
}

TEST(damagedSabersAreRefused) {
    const File good = smallSaber();
    CHECK_THROWS(readSaber({}), UserError);
    CHECK_THROWS(readSaber(std::span(good).first(good.size() - 4)), UserError);
    // Whatever byte is wrong, reading and drawing end with an error or with a saber.
    for (std::size_t index = 0; index < good.size() * 2; index++) {
        File changed = good;
        changed[index / 2] = static_cast<unsigned char>(changed[index / 2] ^ (index % 2 * 126 + 1));
        try {
            const SaberMesh mesh = readSaber(changed);
            SaberDrawing(mesh, {{}, {}, {}, {}, {}});
        } catch (const UserError&) {
            continue;
        }
    }
}

TEST(sabersAreFoundOnTheSiteAndInstalled) {
    const std::string site = "https://site.example";
    const File file = smallSaber();
    const std::string hash = sha256(std::as_bytes(std::span(file)));
    const auto entry = [&](const std::string& id, const std::string& url) {
        return Json{{"id", id},          {"title", "Spark"}, {"description", ""}, {"maker", "Mia"},      {"downloads", 4},
                    {"publishedAt", ""}, {"modelUrl", url},  {"modelBytes", 1},   {"modelSha256", hash}, {"somethingNew", true}};
    };
    FixedSite client;
    client.contents[site + "/api/files/a.saber"] = std::string(file.begin(), file.end());
    client.contents[site + "/api/v1/sabers?sort=new&page=1&query=a%26b"] = Json{
        {"hasMore", true},
        {"sabers",
         {entry("a1", site + "/api/files/a.saber"), entry("../a", site + "/api/files/a.saber"),
          entry("a2", "https://elsewhere.example/a.saber")}}}.dump();

    SaberSite sabers(client, site);
    const SiteSaberPage page = sabers.search("a&b", 1, CancellationToken());
    CHECK(page.hasMore && page.sabers.size() == 1 && page.sabers.front().maker == "Mia");

    const SaberShelf shelf = emptyShelf("site");
    SiteSaber saber = page.sabers.front();
    saber.modelSha256 = std::string(64, '0');
    CHECK_THROWS(sabers.download(saber, shelf, CancellationToken(), [](double) {}), UserError);
    CHECK(shelf.installed().empty());
    sabers.download(page.sabers.front(), shelf, CancellationToken(), [](double) {});
    CHECK(shelf.installed().size() == 1 && shelf.installed().front().title == "Spark" && shelf.isInstalled("a1"));
    CHECK(shelf.mesh({SaberSource::Site, "a1"}, std::nullopt));
    shelf.remove("a1");
    CHECK(shelf.installed().empty() && !shelf.mesh({SaberSource::Site, "a1"}, std::nullopt));

    client.contents[site + "/api/v1/sabers?sort=new&page=0&query="] = R"({"sabers": [{}], "hasMore": false})";
    CHECK_THROWS(sabers.search("", 0, CancellationToken()), UserError);
}

TEST(whatIsNoSaberIsNotInstalled) {
    const SaberShelf shelf = emptyShelf("refused");
    const File text(100, 'x');
    CHECK_THROWS(shelf.install({"a1", "Title", "Maker"}, text), UserError);
    CHECK_THROWS(shelf.install({"../a1", "Title", "Maker"}, smallSaber()), UserError);
    CHECK(shelf.installed().empty());
}

TEST(theChosenSaberAndItsColorsAreKept) {
    const SaberShelf shelf = emptyShelf("choice");
    CHECK(shelf.settings() == SaberSettings{});
    const SaberSettings settings{.saber = {SaberSource::Own, "helix"}, .colors = SaberColors{.left = {0.5f, 0, 1}, .right = {0, 1, 0.25f}}};
    shelf.setSettings(settings);
    CHECK(shelf.settings() == settings);
    std::ofstream(root / "choice" / "choice.json") << R"({"source": 3})";
    CHECK(shelf.settings() == SaberSettings{});
}

TEST(theLevelsSaberIsShownIfThePlayerWantsIt) {
    const SaberShelf shelf = emptyShelf("level");
    const SaberChoice level{SaberSource::Level, ""};
    CHECK(shelf.mesh(level, RecommendedSaber{true, "katana"}));
    CHECK(!shelf.mesh(level, RecommendedSaber{false, "a1"}));
    CHECK(!shelf.mesh(level, std::nullopt));
    CHECK(!shelf.mesh({}, RecommendedSaber{true, "katana"}));
}
