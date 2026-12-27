// What the mod makes of light shows by itself. show_cases_tests.cpp compares the maths with the site's.
#include "../decoration/src/drawing_places.hpp"
#include "autochart/errors.hpp"
#include "decoration/detail_control.hpp"
#include "decoration/stage_pose.hpp"
#include "decoration/stage_search.hpp"
#include "testing.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <iterator>
#include <numeric>
#include <random>

using namespace autochart;
using Json = nlohmann::json;

namespace {

ElementShow showOfElements(const Json& elements, const Json& more = Json::object()) {
    Json file = more;
    file["version"] = 1;
    file["elements"] = elements;
    return std::get<ElementShow>(readShow(file.dump()));
}

std::vector<float> sizesOf(const ShowScene& scene) {
    std::vector<float> sizes;
    for (const ShownCopy& copy : scene.copies()) {
        sizes.push_back(lightSize(copy.kind));
    }
    return sizes;
}

std::pair<Triple, Triple> boundsOf(const ShapePart& part) {
    Triple low = part.corners.front().position;
    Triple high = low;
    for (const ShapeCorner& corner : part.corners) {
        std::ranges::transform(low, corner.position, low.begin(), [](float first, float second) { return std::min(first, second); });
        std::ranges::transform(high, corner.position, high.begin(), [](float first, float second) { return std::max(first, second); });
    }
    return {low, high};
}

// A show from the file to the drawing.
class DrawnShow {
public:
    explicit DrawnShow(ElementShow show, const ShowDrawing::Options& options = {})
        : scene(std::move(show), false), limit(sizesOf(scene), scene.stageParts().size()), drawing(options) {}

    // So long after the last moment that no light has to wait for its turn.
    const ShowDrawing& at(double beat, const DrawingDetail& detail = {}) {
        seconds += 10;
        limit.reset();
        scene.update({beat, 120}, {}, {});
        limit.apply(scene, seconds);
        drawing.draw(scene, limit, detail);
        return drawing;
    }

private:
    ShowScene scene;
    FlashLimit limit;
    ShowDrawing drawing;
    double seconds = 0;
};

std::size_t instanceCount(const ShowDrawing& drawing) {
    std::size_t count = 0;
    for (const InstanceBatch& batch : drawing.batches()) {
        CHECK(batch.matrices.size() == batch.colors.size());
        count += batch.matrices.size();
    }
    return count;
}

bool isEmpty(const ShowDrawing& drawing) {
    return instanceCount(drawing) == 0 && drawing.painted().triangles().empty();
}

// Every kind in every look, spread out in front of the player.
Json oneOfEach() {
    Json elements = Json::array();
    for (std::size_t kind = 0; kind < builtInKindCount; kind++) {
        for (const char* look : {"light", "lamp", "solid", "glass"}) {
            const auto number = static_cast<double>(elements.size());
            Json element{{"id", std::to_string(elements.size())},
                         {"kind", elementKinds.at(kind)},
                         {"position", {std::fmod(number, 11) - 5, 2, -10 - number}},
                         {"rotation", {number, 2 * number, 3 * number}}};
            if (isPiece(kind)) {
                element["look"] = look;
            }
            elements.push_back(element);
        }
    }
    return elements;
}

Json dotsInARow(int count, const Json& more = Json::object()) {
    Json dots{{"id", "dots"}, {"kind", "dot"}, {"position", {0, 2, -10}}, {"arrangement", {{"type", "row"}, {"count", count}}}};
    dots.update(more);
    return Json::array({dots});
}

void checkMesh(const PaintedCopies& mesh) {
    CHECK(mesh.positions().size() == mesh.colors().size() && mesh.triangles().size() % 3 == 0);
    CHECK(std::ranges::all_of(mesh.triangles(), [&](std::uint32_t corner) { return corner < mesh.positions().size(); }));
    CHECK(std::ranges::all_of(mesh.positions(), [](const Triple& place) { return std::isfinite(place[0] + place[1] + place[2]); }));
}

void checkBatch(const InstanceBatch& batch) {
    for (const InstanceMatrix& matrix : batch.matrices) {
        CHECK(std::isfinite(std::accumulate(matrix.begin(), matrix.end(), 0.0f)));
        // The game's z points away from the player.
        CHECK(matrix[14] > 5);
    }
    for (const InstanceColor& color : batch.colors) {
        CHECK(std::ranges::all_of(color, [](float part) { return part >= 0 && part <= 1; }));
    }
}

Vector vectorOf(const Triple& place) {
    return {place[0], place[1], place[2]};
}

// How often a surface around the middle goes around it, with the sign of its winding.
double volumeOf(const ShapePart& part) {
    double volume = 0;
    for (std::size_t first = 0; first < part.indices.size(); first += 3) {
        const auto corner = [&](std::size_t index) { return vectorOf(part.corners[part.indices[first + index]].position); };
        volume += dot(corner(0), cross(corner(1), corner(2))) / 6;
    }
    return volume;
}

std::string damaged(std::string file, std::mt19937& random) {
    constexpr std::string_view letters = "0123456789-.e[]{},:\"axnull";
    const std::size_t changes = 1 + random() % 3;
    for (std::size_t change = 0; change < changes; change++) {
        file[random() % file.size()] = letters[random() % letters.size()];
    }
    return file;
}

void readAndDraw(const std::string& file) {
    ShowFile show = readShow(file);
    if (std::holds_alternative<SharedShow>(show)) {
        return;
    }
    DrawnShow drawn(std::move(std::get<ElementShow>(show)));
    checkMesh(drawn.at(0).painted());
    checkMesh(drawn.at(3.5).painted());
}

}

TEST(everyKindAndLookIsDrawn) {
    for (const bool hasInstances : {true, false}) {
        DrawnShow drawn(showOfElements(oneOfEach()), {.hasInstances = hasInstances, .mostPaintedCorners = 1'000'000});
        for (const MeshDetail mesh : {MeshDetail::Fine, MeshDetail::Coarse}) {
            const ShowDrawing& drawing = drawn.at(0, {.mesh = mesh});
            CHECK(drawing.omittedCopies() == 0 && !drawing.painted().triangles().empty());
            checkMesh(drawing.painted());
            std::ranges::for_each(drawing.batches(), checkBatch);
            CHECK((instanceCount(drawing) > 0) == hasInstances);
        }
    }
}

TEST(solidPiecesTurnTheirOutsideToTheFront) {
    for (const char* kind : {"box", "bar", "sphere", "cylinder", "capsule"}) {
        for (const MeshDetail detail : {MeshDetail::Fine, MeshDetail::Coarse}) {
            CHECK(volumeOf(plainPiece(kindNamed(kind), detail)) > 0);
        }
    }
    // With a side for each direction, nothing is left of a surface.
    CHECK(std::abs(volumeOf(plainPiece(kindNamed("disc")))) < 0.0001);
}

TEST(roundPiecesHaveACoarseForm) {
    for (const char* kind : {"disc", "sphere", "cylinder", "capsule", "arc"}) {
        const std::size_t number = kindNamed(kind);
        CHECK(plainPiece(number, MeshDetail::Coarse).corners.size() < plainPiece(number, MeshDetail::Fine).corners.size());
    }
}

TEST(thousandsOfPiecesTakeFewCalls) {
    DrawnShow drawn(showOfElements(dotsInARow(5000)));
    const ShowDrawing& drawing = drawn.at(0);
    CHECK(instanceCount(drawing) == 10'000 && drawing.painted().triangles().empty());
    const auto used = std::ranges::count_if(drawing.batches(), [](const InstanceBatch& batch) { return !batch.matrices.empty(); });
    CHECK(used == 1);
}

TEST(darkCopiesAreNotDrawn) {
    const Json cues = Json::parse(R"([{"beat": 4, "delay": 1, "brightness": 1}, {"beat": 20, "brightness": 0}])");
    DrawnShow drawn(showOfElements(dotsInARow(4, {{"brightness", 0}, {"glow", 0}, {"cues", cues}})));
    CHECK(isEmpty(drawn.at(3)));
    for (std::size_t copies = 1; copies <= 4; copies++) {
        CHECK(instanceCount(drawn.at(3.5 + static_cast<double>(copies))) == copies);
    }
    CHECK(isEmpty(drawn.at(21)));
    // The player may jump back in the song.
    CHECK(instanceCount(drawn.at(5.5)) == 2);
}

TEST(whatStaysTheSameIsNotPaintedAgain) {
    const Json elements = Json::parse(R"([
        {"id": "still", "kind": "helix", "position": [0, 2, -10]},
        {"id": "fading", "kind": "helix", "position": [0, 2, -20], "cues": [{"beat": 10, "duration": 4, "brightness": 0.5}]},
        {"id": "moving", "kind": "helix", "position": [0, 2, -30], "cues": [{"beat": 20, "duration": 4, "position": [1, 2, -30]}]}
    ])");
    DrawnShow drawn(showOfElements(elements));
    drawn.at(0);
    const PaintedCopies& still = drawn.at(1).painted();
    CHECK(!still.hasNewPositions() && !still.hasNewColors() && !still.hasNewTriangles());
    const PaintedCopies& fading = drawn.at(12).painted();
    CHECK(!fading.hasNewPositions() && fading.hasNewColors());
    drawn.at(14);
    const PaintedCopies& moving = drawn.at(22).painted();
    CHECK(moving.hasNewPositions());
}

TEST(paintedCopiesLieOverThoseBehindThem) {
    Json elements = Json::array();
    for (const int distance : {10, 40, 20, 30}) {
        elements.push_back({{"id", std::to_string(distance)}, {"kind", "box"}, {"look", "glass"}, {"position", {0, 2, -distance}}});
    }
    DrawnShow drawn(showOfElements(elements));
    const PaintedCopies& mesh = drawn.at(0).painted();
    const auto depthOf = [&](std::size_t triangle) { return std::round(mesh.positions()[mesh.triangles()[triangle * 3]][2] / 10); };
    CHECK(!mesh.triangles().empty());
    for (std::size_t triangle = 1; triangle < mesh.triangles().size() / 3; triangle++) {
        CHECK(depthOf(triangle) <= depthOf(triangle - 1));
    }
}

TEST(hazeGoesFirstThenCornersThenTheSmallest) {
    Json elements = dotsInARow(10, {{"scale", {0.1, 0.1, 0.1}}});
    elements.push_back({{"id", "large"}, {"kind", "sphere"}, {"position", {0, 2, -10}}, {"scale", {5, 5, 5}}});
    DrawnShow drawn(showOfElements(elements));
    CHECK(instanceCount(drawn.at(0)) == 22);
    CHECK(instanceCount(drawn.at(0, {.hasHaze = false})) == 11);
    const ShowDrawing& few = drawn.at(0, {.hasHaze = false, .mesh = MeshDetail::Coarse, .keptShare = 0.1f});
    CHECK(few.omittedCopies() > 0 && few.omittedCopies() <= 10);
    CHECK(few.batches()[kindNamed("sphere") * 2].matrices.size() == 1);
}

TEST(tooMuchToPaintLosesTheSmallestCopies) {
    Json elements = Json::array();
    for (int index = 0; index < 50; index++) {
        elements.push_back({{"id", std::to_string(index)}, {"kind", "helix"}, {"position", {0, 2, -10 - index}}});
    }
    const std::size_t most = 10'000;
    DrawnShow drawn(showOfElements(elements), {.hasInstances = true, .mostPaintedCorners = most});
    const ShowDrawing& drawing = drawn.at(0);
    CHECK(drawing.omittedCopies() > 0 && drawing.omittedCopies() < 50);
    CHECK(!drawing.painted().positions().empty() && drawing.painted().positions().size() <= most);
    checkMesh(drawing.painted());
}

TEST(aSlowHeadsetGetsLessAndAQuickOneAllOfIt) {
    constexpr double target = 1.0 / 90;
    DetailControl control;
    const auto run = [&](double frame, int count) {
        for (int index = 1; index < count; index++) {
            control.update(frame, target);
        }
        return control.update(frame, target);
    };
    CHECK(run(target, 1000) == DrawingDetail{});
    // A single hitch is forgiven, and so is loading a level.
    CHECK(run(0.1, 1) == DrawingDetail{} && run(3, 1) == DrawingDetail{});
    CHECK(run(target, 100) == DrawingDetail{});
    const DrawingDetail less = run(target * 2, 30);
    CHECK(!less.hasHaze && less.mesh == MeshDetail::Fine && less.keptShare == 1);
    CHECK(run(target * 2, 30).mesh == MeshDetail::Coarse);
    CHECK(run(target * 2, 1000).keptShare < 0.5f);
    CHECK(run(target, 90 * 1000) == DrawingDetail{});
}

TEST(stageObjectsAreFoundByTheirPaths) {
    const std::string path = "BigMirrorEnvironment.[0]Environment.[17]Construction.[2]Ring(Clone)";
    const auto isFound = [&](const std::string& search, FindPlace place) {
        return isFoundBy({.path = search, .place = place, .duplicates = std::nullopt, .isRelit = false}, path);
    };
    CHECK(isFound(path, FindPlace::Whole) &&
          isFound("BigMirrorEnvironment.[*]Environment.[*]Construction.[*]Ring(Clone)", FindPlace::Whole));
    CHECK(!isFound("[17]Construction", FindPlace::Whole) && isFound("[17]Construction", FindPlace::Anywhere));
    CHECK(isFound("[*]Ring(Clone)", FindPlace::End) && !isFound("[*]Construction", FindPlace::End));
    CHECK(isFound("BigMirrorEnvironment.[*]", FindPlace::Start) && !isFound("[0]Environment", FindPlace::Start));
    // A star stands for a number and nothing else.
    CHECK(!isFound("BigMirrorEnvironment.*.[17]Construction.[2]Ring(Clone)", FindPlace::Whole));
    // A search that would take a simple matcher forever.
    CHECK(!isFoundBy({.path = std::string(50, '*') + "x", .place = FindPlace::Anywhere, .duplicates = std::nullopt, .isRelit = false},
                     std::string(5000, '7')));
}

TEST(allObjectsOfAStageAreFoundAsQuicklyAsOne) {
    StagePaths stage;
    std::vector<std::string> paths;
    for (int index = 0; index < 60; index++) {
        paths.push_back("Stage.[0]Environment.[" + std::to_string(index) + "]Ring" + std::to_string(index % 7));
        stage.add(paths.back());
    }
    for (const char* text : {"Stage.[0]Environment.[4]Ring4", "Stage.[0]Environment.[*]Ring3", "Stage.[*]Environment.[1*]Ring*", "[*]Ring5",
                             "Ring1", "Stage", "Nothing", "*", ""}) {
        for (const FindPlace place : {FindPlace::Whole, FindPlace::Start, FindPlace::End, FindPlace::Anywhere}) {
            const StageSearch search{.path = text, .place = place, .duplicates = std::nullopt, .isRelit = false};
            std::vector<std::size_t> expected;
            for (std::size_t index = 0; index < paths.size(); index++) {
                if (isFoundBy(search, paths[index])) {
                    expected.push_back(index);
                }
            }
            CHECK(stage.find(search) == expected);
        }
    }
    CHECK(stage.find({.path = "Stage.[0]Environment.[*]Ring3", .place = {}, .duplicates = std::nullopt, .isRelit = false}).size() == 9);
}

TEST(stageObjectsStandWhereAPieceInTheirPlaceWould) {
    // The same places for a stage object at rest in the origin and for a dot, which is drawn as its matrix says.
    const Triple position{3, 2, -12};
    const Triple rotation{20, -130, 75};
    const Triple scale{2, -3, 0.5f};
    const Affine around = standing({1, 5, -2}, {-40, 60, 10}, {2, 2, 2});
    const Affine expected = around * standing(position, rotation, scale);
    StagePart part{.position = position, .rotation = rotation, .scale = scale, .around = around};
    const StagePose pose = movedPose(part, {});
    const auto& [x, y, z, w] = pose.rotation;
    CHECK(std::abs(x * x + y * y + z * z + w * w - 1) < 0.0001f);
    for (const Triple& corner : {Triple{0, 0, 0}, Triple{1, 0, 0}, Triple{0, 1, 0}, Triple{0, 0, 1}}) {
        // The object's own z points the other way as well.
        const Vector sized{corner[0] * pose.scale[0], corner[1] * pose.scale[1], -corner[2] * pose.scale[2]};
        const Vector axis{x, y, z};
        const Vector side = cross(axis, sized);
        const Vector further = cross(axis, side);
        const Triple wanted = applied(expected, corner);
        for (std::size_t index = 0; index < 3; index++) {
            const double place = pose.position.at(index) + sized.at(index) + 2 * (w * side.at(index) + further.at(index));
            const std::array<double, 3> signs{1, 1, -1};
            CHECK(std::abs(place - signs.at(index) * wanted.at(index)) < 0.0005);
        }
    }
}

TEST(stageObjectsKeepWhatAShowDoesNotSay) {
    const StagePose rest{.position = {1, 2, 3}, .rotation = {0, 1, 0, 0}, .scale = {4, 5, 6}};
    CHECK(movedPose({}, rest) == rest && !isMoved({}) && !isTurned({}) && !isResized({}));
    const StagePart onlyMoved{.position = Triple{7, 8, -9}};
    CHECK(movedPose(onlyMoved, rest) == (StagePose{.position = {7, 8, 9}, .rotation = rest.rotation, .scale = rest.scale}));
    CHECK(isMoved(onlyMoved) && !isTurned(onlyMoved) && !isResized(onlyMoved));
    const StagePart inAGroup{.around = moved({0, 10, 0})};
    const StagePose lifted = movedPose(inAGroup, rest);
    CHECK(lifted.position == (Triple{1, 12, 3}) && std::abs(lifted.scale[2] - 6) < 0.0001f && std::abs(lifted.rotation[1] - 1) < 0.0001f);
    // Something without a size has no direction to take.
    const StagePart flat{.scale = Triple{0, 1, 1}, .around = moved({0, 10, 0})};
    CHECK(movedPose(flat, rest).rotation == rest.rotation);
}

TEST(theLastElementOfAStageObjectThatSaysSomethingWins) {
    ShowScene scene(showOfElements(Json::parse(R"([
        {"id": "hidden", "kind": "stageObject", "find": "Ring", "brightness": 0, "glow": 3, "position": [1, 2, 3]},
        {"id": "other", "kind": "stageObject", "find": "Laser", "brightness": 0.5},
        {"id": "shown", "kind": "stageObject", "find": "Ring", "brightness": 1, "glow": 1, "scale": [2, 2, 2]},
        {"id": "silent", "kind": "stageObject", "find": "Ring"}
    ])")),
                    false);
    scene.update({0, 120}, {}, {});
    const std::array<std::size_t, 3> ofRing{0, 2, 3};
    const StagePart ring = mergedPart(scene.stageParts(), ofRing);
    CHECK(ring.brightness == 1.0f && ring.glow == 1.0f && !ring.color && !ring.rotation);
    CHECK(ring.position == (Triple{1, 2, 3}) && ring.scale == (Triple{2, 2, 2}));

    const std::array inGroups{StagePart{.around = moved({0, 1, 0})}, StagePart{.around = moved({0, 2, 0})}, StagePart{}};
    CHECK(mergedPart(inGroups, std::array<std::size_t, 3>{0, 1, 2}).around == moved({0, 2, 0}));
}

TEST(namesMayNotLeadToSomebodysFiles) {
    const auto stageObject = [](const char* id, const char* find) {
        return Json::array({{{"id", id}, {"kind", "stageObject"}, {"find", find}}});
    };
    showOfElements(stageObject("home", "Environment.[0]Home/users/"));
    for (const char* path : {"/home/someone/show", "/Users/someone", "FILE:///show", "C:\\show", "d:/show", "\\\\server\\show", "~/show"}) {
        CHECK_THROWS(showOfElements(stageObject("a", path)), UserError);
        CHECK_THROWS(showOfElements(stageObject(path, "Ring")), UserError);
    }
}

TEST(uploadedShapesHaveOneOrTwoChannels) {
    const auto withChannels = [](std::size_t count) {
        return Json::array({{{"id", "a"}, {"kind", "uploaded"}, {"shape", "one"}, {"channels", Json(count, Json::object())}}});
    };
    CHECK(showOfElements(withChannels(1)).elements.front().channels.size() == 1);
    CHECK(showOfElements(withChannels(2)).elements.front().channels.size() == 2);
    CHECK_THROWS(showOfElements(withChannels(3)), UserError);
}

TEST(piecesAreAsLargeAsOnTheSite) {
    std::ifstream file("decoration/assets/elements.shapes", std::ios::binary);
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file), {}};
    const std::vector<ElementShape> site = readShapes(bytes);
    for (std::size_t kind = 0; kind < pieceKindCount; kind++) {
        const auto [low, high] = boundsOf(shapeOf(kind).glow);
        const auto [siteLow, siteHigh] = boundsOf(site.at(kind).glow);
        for (std::size_t axis = 0; axis < 3; axis++) {
            CHECK(std::abs(low.at(axis) - siteLow.at(axis)) < 0.01f && std::abs(high.at(axis) - siteHigh.at(axis)) < 0.01f);
        }
    }
}

TEST(damagedShowsAreRefusedOrDrawn) {
    const Json show = Json::parse(R"({
        "version": 1,
        "elements": [
            {"id": "a", "kind": "dot", "position": [1, 2, -9], "arrangement": {"type": "ring", "count": 12, "radius": 4},
             "cues": [{"beat": 1, "duration": 2, "easing": "outBack", "delay": 0.1, "degrees": 90, "color": "left"}]},
            {"id": "b", "kind": "portal", "mirror": "swapped", "scale": [2, 2, 2], "motion": {"type": "spin", "speed": 0.2},
             "cues": [{"beat": 2, "repeat": 3, "position": [[0, 1, 2, -9], [1, 4, 2, -9, "inSine", "spline"]]}]},
            {"id": "c", "kind": "stageObject", "find": "Ring", "where": "anywhere", "duplicates": 3}
        ],
        "groups": [{"id": "g", "members": ["a", {"id": "b", "from": 1, "to": 3}], "order": "random",
                    "cues": [{"beat": 3, "each": true, "delay": 0.5, "scale": {"path": "p"}}]}],
        "paths": {"p": [[0, 1, 1, 1], [2, 3, 3, 3]]},
        "stage": {"cues": [{"beat": 1, "brightness": 0.5, "fogDensity": 0.1}]}
    })");
    const std::string file = show.dump();
    readAndDraw(file);
    std::mt19937 random(7);
    int drawn = 0;
    for (int run = 0; run < 3000; run++) {
        try {
            readAndDraw(damaged(file, random));
            drawn++;
        } catch (const UserError&) {
            continue;
        }
    }
    CHECK(drawn > 100 && drawn < 2900);
}

TEST(endlesslyNestedFilesAreRefused) {
    CHECK_THROWS(readShow(std::string(1'000'000, '[')), UserError);
    CHECK_THROWS(readShow(R"({"version": 1, "elements": )" + std::string(500'000, '[') + std::string(500'000, ']') + "}"), UserError);
}

TEST(manyLightsTogetherDoNotFlashMoreThanThreeTimesASecond) {
    // Each blinks slowly enough by itself, but all of them together do not.
    Json elements = Json::array();
    for (int index = 0; index < 4; index++) {
        const double start = index * 0.25;
        const Json blinking = Json::array({{start, 1}, {start + 0.12, 1}, {start + 0.12, 0}, {1, 0}});
        elements.push_back({{"id", std::to_string(index)},
                            {"kind", "box"},
                            {"brightness", 0},
                            {"scale", {4, 4, 4}},
                            {"position", {(index - 1.5) * 6, 2, -8}},
                            {"cues", {{{"beat", 0}, {"duration", 1}, {"repeat", 100}, {"brightness", blinking}}}}});
    }
    ShowScene scene(showOfElements(elements), false);
    FlashLimit limit(sizesOf(scene), 0);
    std::vector<double> rises;
    double lastLight = 0;
    for (int frame = 0; frame < 900; frame++) {
        const double seconds = frame / 90.0;
        scene.update({seconds * 2, 120}, {}, {});
        limit.apply(scene, seconds);
        double light = 0;
        for (std::size_t index = 0; index < scene.copies().size(); index++) {
            light += scene.copies()[index].brightness * limit.copyShares()[index];
        }
        if (light > 0.5 && lastLight <= 0.5) {
            rises.push_back(seconds);
        }
        lastLight = light;
    }
    CHECK(rises.size() > 10);
    for (std::size_t index = 3; index < rises.size(); index++) {
        CHECK(rises[index] - rises[index - 3] > 0.98);
    }
}
