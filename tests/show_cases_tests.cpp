// Runs the shared test cases of the light element format. element_cases.json is a copy of the site's
// tests/cases/elements.json: shows, and what the site makes of them at some beats.
#include "../decoration/src/member_order.hpp"
#include "autochart/errors.hpp"
#include "decoration/element_shapes.hpp"
#include "decoration/flash_guard.hpp"
#include "decoration/show_file.hpp"
#include "testing.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <fstream>
#include <iostream>
#include <iterator>

using namespace autochart;
using Json = nlohmann::json;

namespace {

const std::filesystem::path root = "build/test-work/show-cases";

const Json& cases() {
    static const Json content = [] {
        std::ifstream file("tests/element_cases.json");
        return Json::parse(file);
    }();
    return content;
}

void expect(bool isRight, const std::string& what) {
    if (!isRight) {
        throw std::runtime_error(what);
    }
}

// The stored numbers have six decimals and places are computed with float.
void expectNumber(double number, const Json& expected, const std::string& what) {
    const double wanted = expected.get<double>();
    const double tolerance = 0.0001 * std::max(1.0, std::abs(wanted));
    expect(std::abs(number - wanted) <= tolerance, what + ": " + std::to_string(number) + " instead of " + std::to_string(wanted));
}

template <typename Numbers>
void expectNumbers(const Numbers& numbers, const Json& expected, const std::string& what) {
    expect(std::size(numbers) == expected.size(), what + ": count");
    std::size_t index = 0;
    for (const auto number : numbers) {
        expectNumber(number, expected[index], what + "/" + std::to_string(index));
        index++;
    }
}

template <typename Value>
void expectOptional(const std::optional<Value>& value, const Json& owner, const std::string& name, const std::string& what) {
    expect(value.has_value() == owner.contains(name), what + "/" + name + ": there or not");
    if (!value.has_value()) {
        return;
    }
    if constexpr (std::is_same_v<Value, Triple>) {
        expectNumbers(*value, owner.at(name), what + "/" + name);
    } else {
        expectNumber(*value, owner.at(name), what + "/" + name);
    }
}

// The cases list the axes one after the other, then the place.
std::array<double, 12> inColumnOrder(const Affine& matrix) {
    std::array<double, 12> columns{};
    for (std::size_t index = 0; index < columns.size(); index++) {
        columns.at(index) = matrix.at(index % 3 * 4 + index / 3);
    }
    return columns;
}

Rgb rgbOf(const std::string& hex) {
    const auto part = [&](std::size_t index) { return static_cast<float>(std::stoi(hex.substr(1 + index * 2, 2), nullptr, 16)) / 255; };
    return {part(0), part(1), part(2)};
}

StageLights lightsOfStage(bool hasGroups) {
    const Json& surroundings = cases().at("surroundings");
    const Json& palette = surroundings.at("palette");
    StageLights lights;
    lights.left = rgbOf(palette.at("left"));
    lights.right = rgbOf(palette.at("right"));
    lights.white = rgbOf(palette.at("white"));
    lights.leftBoost = rgbOf(palette.at("leftBoost"));
    lights.rightBoost = rgbOf(palette.at("rightBoost"));
    if (!hasGroups) {
        for (std::size_t type = 0; type < lights.events.size(); type++) {
            lights.events.at(type) = surroundings.at("events")[type].get<Rgb>();
        }
        return lights;
    }
    for (const Json& group : surroundings.at("groups")) {
        lights.groups.push_back({.id = group.at("id").get<int>(), .lamps = group.at("lamps").get<std::vector<Rgb>>()});
    }
    return lights;
}

StageTurns turnsOfStage() {
    const Json& surroundings = cases().at("surroundings");
    return {.rings = surroundings.at("rings").get<std::vector<float>>(),
            .leftLasers = surroundings.at("leftLasers").get<std::vector<float>>(),
            .rightLasers = surroundings.at("rightLasers").get<std::vector<float>>()};
}

SongMoment momentAt(double beat) {
    return {.beat = beat, .beatsPerMinute = cases().at("surroundings").at("beatsPerMinute").get<double>()};
}

ElementShow showIn(const Json& file) {
    return std::get<ElementShow>(readShow(file.dump()));
}

void expectChannels(const ShownCopy& copy, const Json& expected, const std::string& what) {
    expect(copy.channelCount == expected.size(), what + ": channels");
    for (std::size_t index = 0; index < expected.size(); index++) {
        const ChannelShine& shine = copy.channels.at(index);
        const Json& wanted = expected[index];
        const std::string place = what + "/channel " + std::to_string(index);
        expectNumbers(shine.rgb, Json::array({wanted[0], wanted[1], wanted[2]}), place);
        expect(static_cast<int>(shine.effect) == wanted[3].get<int>(), place + ": effect");
        // Where a run is matters only to the effects that go along a shape.
        if (shine.effect != ShapeEffect::None) {
            expectNumber(shine.run, wanted[4], place + "/run");
        }
    }
}

void expectCopies(std::span<const ShownCopy> copies, const Json& expected, const std::string& what) {
    expect(copies.size() == expected.size(), what + ": number of copies");
    for (std::size_t index = 0; index < copies.size(); index++) {
        const ShownCopy& copy = copies[index];
        const Json& wanted = expected[index];
        const std::string place = what + ", " + wanted.at("id").get<std::string>() + " " + std::to_string(index);
        expectNumber(copy.brightness, wanted.at("brightness"), place + "/brightness");
        if (copy.brightness == 0) {
            continue;
        }
        expectNumbers(inColumnOrder(copy.matrix), wanted.at("matrix"), place + "/matrix");
        expectNumber(copy.glow, wanted.at("glow"), place + "/glow");
        expectChannels(copy, wanted.at("channels"), place);
    }
}

void expectParts(std::span<const StagePart> parts, const Json& expected, const std::string& what) {
    expect(parts.size() == expected.size(), what + ": number of stage objects");
    for (std::size_t index = 0; index < parts.size(); index++) {
        const StagePart& part = parts[index];
        const Json& wanted = expected[index];
        const std::string place = what + ", " + wanted.at("id").get<std::string>() + " " + std::to_string(part.copy);
        expect(part.copy == wanted.at("copy").get<int>(), place + ": copy");
        expectOptional(part.position, wanted, "position", place);
        expectOptional(part.rotation, wanted, "rotation", place);
        expectOptional(part.scale, wanted, "scale", place);
        expectOptional(part.brightness, wanted, "brightness", place);
        expectOptional(part.color, wanted, "color", place);
        expectNumber(part.glow.value_or(1), wanted.at("glow"), place + "/glow");
        expectNumbers(inColumnOrder(part.around), wanted.at("around"), place + "/around");
    }
}

void expectMood(const StageMood& mood, const Json& expected, const std::string& what) {
    expectNumber(mood.brightness, expected.at("brightness"), what + "/stage brightness");
    expectOptional(mood.fogDensity, expected, "fogDensity", what);
    expectOptional(mood.fogOffset, expected, "fogOffset", what);
    expectOptional(mood.fogFloor, expected, "fogFloor", what);
    expectOptional(mood.fogHeight, expected, "fogHeight", what);
}

void expectMoment(ShowScene& scene, const Json& show, const Json& moment) {
    const double beat = moment.at("beat").get<double>();
    const std::string what = show.at("name").get<std::string>() + ", beat " + std::to_string(beat);
    scene.update(momentAt(beat), lightsOfStage(show.at("hasGroups").get<bool>()), turnsOfStage());
    expectCopies(scene.copies(), moment.at("copies"), what);
    expectParts(scene.stageParts(), moment.at("stage").at("objects"), what);
    expectMood(scene.stageMood(), moment.at("stage").at("values"), what);
}

std::vector<float> sizesOf(const ShowScene& scene) {
    std::vector<float> sizes;
    for (const ShownCopy& copy : scene.copies()) {
        sizes.push_back(lightSize(copy.kind));
    }
    return sizes;
}

void expectFlashes(const Json& flash) {
    ShowScene scene(showIn(flash.at("show")), false);
    FlashLimit limit(sizesOf(scene), scene.stageParts().size());
    for (const Json& frame : flash.at("frames")) {
        const std::string what = flash.at("name").get<std::string>() + ", second " + frame.at("seconds").dump();
        // The stored beats are rounded.
        const double seconds = std::round(frame.at("seconds").get<double>() * 360) / 360;
        scene.update(momentAt(seconds * 2), lightsOfStage(false), turnsOfStage());
        limit.apply(scene, seconds);
        expectNumbers(limit.copyShares(), frame.at("shares"), what);
        expectNumbers(limit.partShares(), frame.at("stageShares"), what + ", stage objects");
        const float brightness = scene.stageMood().brightness * limit.stageShare();
        expectNumber(brightness, frame.at("stageBrightness"), what + ", stage");
    }
}

void writeFolder(const Json& folder) {
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    for (const Json& beatmap : folder.at("beatmaps")) {
        std::ofstream(root / beatmap.get<std::string>()) << "{}";
    }
    for (const auto& [name, content] : folder.at("files").items()) {
        std::ofstream(root / name) << content.dump();
    }
}

void expectShowsOf(const Json& folder) {
    const Json& beatmaps = folder.at("beatmaps");
    for (std::size_t index = 0; index < beatmaps.size(); index++) {
        const ElementShow show = showOf(root, beatmaps[index].get<std::string>());
        const Json& expected = folder.at("showOf")[index];
        if (expected.is_null()) {
            CHECK(show.isEmpty());
            continue;
        }
        const Json& file = folder.at("files").at(expected.get<std::string>());
        CHECK(show.elements.size() == file.at("elements").size());
    }
}

}

TEST(showsAreAtEveryBeatAsOnTheSite) {
    CHECK(cases().at("shows").size() > 30);
    for (const Json& show : cases().at("shows")) {
        ShowScene scene(showIn(show.at("show")), show.at("isCalm").get<bool>());
        for (const Json& moment : show.at("moments")) {
            expectMoment(scene, show, moment);
        }
        // The player may jump back in the song.
        for (auto moment = show.at("moments").rbegin(); moment != show.at("moments").rend(); ++moment) {
            expectMoment(scene, show, *moment);
        }
    }
}

TEST(flashesAreHeldBackAsOnTheSite) {
    CHECK(!cases().at("flashes").empty());
    for (const Json& flash : cases().at("flashes")) {
        expectFlashes(flash);
    }
}

TEST(membersOfGroupsTakeTurnsAsOnTheSite) {
    const Json& ranks = cases().at("ranks");
    ElementShow show;
    ElementGroup group;
    for (const Json& place : ranks.at("places")) {
        group.members.push_back({.thing = show.elements.size()});
        show.elements.push_back({.position = place.get<Triple>()});
    }
    const std::array<std::string, 4> orders{"listed", "middle", "distance", "random"};
    for (const Json& example : ranks.at("orders")) {
        group.order = static_cast<MemberOrder>(std::ranges::find(orders, example.at("order").get<std::string>()) - orders.begin());
        group.seed = example.at("seed").get<std::uint32_t>();
        const MemberRanks result = memberRanks(show, group);
        CHECK(result.count == example.at("count").get<std::size_t>());
        for (const MemberRanks::Member& member : result.members) {
            CHECK(member.rank == example.at("ranks")[member.thing].get<std::size_t>());
        }
    }
}

TEST(shapesGiveAsMuchLightAsOnTheSite) {
    for (const auto& [kind, size] : cases().at("sizes").items()) {
        // The mod's shapes store the colour weights of their corners in bytes.
        expect(std::abs(lightSize(kindNamed(kind)) / size.get<double>() - 1) < 0.004, kind);
    }
}

TEST(everyDifficultyHasItsOwnShow) {
    for (const Json& folder : cases().at("folders")) {
        writeFolder(folder);
        if (folder.contains("showOf")) {
            expectShowsOf(folder);
            continue;
        }
        const std::string first = folder.at("beatmaps")[0].get<std::string>();
        CHECK_THROWS(showOf(root, first), UserError);
    }
}

TEST(wrongShowsAreRefusedAsOnTheSite) {
    for (const Json& refused : cases().at("refused")) {
        bool isRefused = false;
        try {
            readShow(refused.at("file").dump());
        } catch (const UserError&) {
            isRefused = true;
        }
        expect(isRefused, refused.at("name").get<std::string>());
    }
}
