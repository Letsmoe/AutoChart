// The beat tracker and the show for the stage whose lamps are lit one by one.
#include "testing.hpp"

#include "autochart/beat_tracker.hpp"
#include "autochart/dragons_show.hpp"
#include "autochart/level_writer.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <random>
#include <set>

using namespace autochart;

namespace {

constexpr int framesPerSecond = 100;

std::vector<float> beatSignal(double spacingFrames, int frameCount, unsigned seed) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> noise(0, 0.15f);
    std::vector<float> probabilities(frameCount);
    std::generate(probabilities.begin(), probabilities.end(), [&] { return noise(random); });
    for (double beat = 20; beat < frameCount; beat += spacingFrames) {
        probabilities[static_cast<int>(beat)] = 0.9f;
    }
    return probabilities;
}

SongPart part(int firstSecond, int endSecond, PartKind kind, int look, bool startsWithDrop = false) {
    return SongPart{firstSecond * framesPerSecond, endSecond * framesPerSecond, kind, startsWithDrop, look, 0.5};
}

const SongPlan plan{
    .parts = {part(0, 16, PartKind::Quiet, 0), part(16, 40, PartKind::Steady, 0), part(40, 64, PartKind::Steady, 1),
              part(64, 72, PartKind::BuildUp, 0), part(72, 104, PartKind::Peak, 0, true), part(104, 120, PartKind::Quiet, 1)},
    .character = {}};
constexpr int dropFrame = 72 * framesPerSecond;

std::vector<int> beatsAt(int beatsPerMinute) {
    std::vector<int> beats;
    for (double seconds = 0; seconds < 120; seconds += 60.0 / beatsPerMinute) {
        beats.push_back(static_cast<int>(seconds * framesPerSecond));
    }
    return beats;
}

bool isLaser(int group) {
    return group >= dragons::LasersBottomLeft && group <= dragons::LasersBottomRight;
}

// The moments at which lasers switch on, each once however many light up.
std::set<int> laserStarts(const GroupLights& show) {
    std::set<int> frames;
    for (const GroupEvent<ColorBox>& event : show.colors) {
        const ColorStep& first = event.boxes.front().steps.front();
        if (isLaser(event.group) && !first.fades && first.brightness > 0) {
            frames.insert(event.frame);
        }
    }
    return frames;
}

int mostWithinASecond(const std::set<int>& frames) {
    std::ptrdiff_t most = 0;
    for (int frame : frames) {
        most = std::max(most, std::distance(frames.lower_bound(frame), frames.lower_bound(frame + framesPerSecond)));
    }
    return static_cast<int>(most);
}

// How many lights jump up or change their colour at each frame. Left out are those that light up lamp by lamp in a
// wave, of which few change at once.
std::map<int, int> jumpsOf(const GroupLights& show) {
    std::map<int, int> jumps;
    for (const LightEvent& event : show.events) {
        const bool isLit = event.type != PeakColors && event.value != lightsOff && event.brightness > 0;
        if (isLit && lightEffect(event.value) != LightEffect::Transition) {
            jumps[event.frame]++;
        }
    }
    for (const GroupEvent<ColorBox>& event : show.colors) {
        if (!isLaser(event.group) && event.group != dragons::RingLamps) {
            continue;
        }
        for (const ColorStep& step : event.boxes.front().steps) {
            if (!step.fades && step.brightness > 0) {
                jumps[event.frame + static_cast<int>(step.seconds * framesPerSecond)]++;
            }
        }
    }
    return jumps;
}

// The moments at which much of the stage jumps at once: three lights or more within a tenth of a second.
std::set<int> stageFlashes(const GroupLights& show) {
    constexpr int sameFlashFrames = framesPerSecond / 10;
    const std::map<int, int> jumps = jumpsOf(show);
    std::set<int> flashes;
    for (const auto& [frame, count] : jumps) {
        int together = 0;
        for (auto jump = jumps.lower_bound(frame); jump != jumps.lower_bound(frame + sameFlashFrames); jump++) {
            together += jump->second;
        }
        const bool isCovered = !flashes.empty() && frame - *flashes.rbegin() < sameFlashFrames;
        if (together >= 3 && !isCovered) {
            flashes.insert(frame);
        }
    }
    return flashes;
}

template <typename Box>
void checkOrder(const std::vector<GroupEvent<Box>>& events) {
    std::map<int, int> latest;
    for (const GroupEvent<Box>& event : events) {
        CHECK(!latest.contains(event.group) || latest[event.group] < event.frame);
        latest[event.group] = event.frame;
        for (const Box& box : event.boxes) {
            CHECK(std::ranges::is_sorted(box.steps, {}, [](const auto& step) { return step.seconds; }));
        }
    }
}

}

TEST(beatsAreFoundInNoise) {
    for (double spacing : {40.0, 46.15, 50.0, 60.0, 70.6}) {
        const std::vector<int> beats = trackBeats(beatSignal(spacing, 6000, 3), framesPerSecond);
        CHECK(std::abs(static_cast<double>(std::ssize(beats)) - 6000 / spacing) <= 2);
        for (int beat : beats) {
            const double phase = std::remainder(beat - 20, spacing);
            CHECK(std::abs(phase) <= 2 || beat < 100);
        }
    }
}

TEST(beatsCopeWithSilence) {
    CHECK(trackBeats({}, framesPerSecond).empty());
    CHECK(trackBeats({0.5f}, framesPerSecond).size() == 1);
    CHECK(std::abs(std::ssize(trackBeats(std::vector<float>(1000), framesPerSecond)) - 20) <= 1);
}

TEST(everyLampEventComesInItsTurn) {
    for (int beatsPerMinute : {70, 120, 184}) {
        const GroupLights show = dragonsShow(plan, beatsAt(beatsPerMinute), framesPerSecond);
        checkOrder(show.colors);
        checkOrder(show.turns);
        checkOrder(show.moves);
        CHECK(std::ranges::is_sorted(show.events, {}, &LightEvent::frame));
    }
}

TEST(lampsAreOutBeforeADropAndTheRingsComeWithIt) {
    const GroupLights show = dragonsShow(plan, beatsAt(120), framesPerSecond);
    std::map<int, double> brightness;
    for (const GroupEvent<ColorBox>& event : show.colors) {
        if (event.frame < dropFrame) {
            brightness[event.group] = event.boxes.back().steps.back().brightness;
        }
    }
    CHECK(brightness.size() == 11);
    CHECK(std::ranges::all_of(brightness, [](const auto& group) { return group.second == 0; }));

    const auto rings =
        std::ranges::find_if(show.moves, [](const auto& event) { return event.group == dragons::RingFrames && event.frame == dropFrame; });
    CHECK(rings != show.moves.end() && rings->boxes.size() == 3);
}

TEST(theAirOfTheStageOnlyFades) {
    const GroupLights show = dragonsShow(plan, beatsAt(184), framesPerSecond);
    std::vector<LightEvent> air;
    std::ranges::copy_if(show.events, std::back_inserter(air), [](const LightEvent& event) { return event.type == dragons::Air; });
    CHECK(air.size() > 10 && air.front().brightness == 0);
    CHECK(std::all_of(air.begin() + 1, air.end(),
                      [](const LightEvent& event) { return lightEffect(event.value) == LightEffect::Transition; }));
}

TEST(lasersKeepTheFlashLimit) {
    for (int beatsPerMinute : {70, 120, 184}) {
        const std::set<int> starts = laserStarts(dragonsShow(plan, beatsAt(beatsPerMinute), framesPerSecond));
        CHECK(starts.size() > 5);
        CHECK(mostWithinASecond(starts) <= flashLimit.stageFlashes);
    }
}

TEST(theWholeStageKeepsTheFlashLimit) {
    for (int beatsPerMinute : {67, 90, 120, 150, 187}) {
        const std::set<int> flashes = stageFlashes(dragonsShow(plan, beatsAt(beatsPerMinute), framesPerSecond));
        CHECK(!flashes.empty());
        CHECK(mostWithinASecond(flashes) <= flashLimit.stageFlashes);
    }
}

TEST(levelsCarryTheLampsOfTheirStage) {
    const std::filesystem::path folder = "build/test-work/dragons-level";
    std::filesystem::create_directories(folder);
    const LevelInfo info{.beatsPerMinute = 60, .stage = Stage::Dragons2};
    GroupLights lights;
    lights.colors.push_back({200,
                             5,
                             {ColorBox{.lamps = {LampFilter::Kind::Sections, 2, 1},
                                       .delay = {3},
                                       .steps = {{0, LampColor::Second, 1}, {0.5, LampColor::Second, 0, true}}}}});
    lights.turns.push_back(
        {100,
         3,
         {TurnBox{.lamps = {LampFilter::Kind::Every, 2, 1}, .degrees = {180}, .axis = Axis::Z, .steps = {{1, 90, Easing::EaseOut}}}}});
    writeLevelFiles(folder, info, {DifficultyChart{.difficulty = Difficulty::Hard}}, lights);

    std::ifstream file(folder / "HardStandard.dat");
    const nlohmann::json chart = nlohmann::json::parse(file);
    const nlohmann::json color = chart["lightColorEventBoxGroups"][0];
    CHECK(color["b"] == 2 && color["g"] == 5);
    CHECK(color["e"][0]["f"]["p"] == 2 && color["e"][0]["f"]["t"] == 1 && color["e"][0]["w"] == 3.5);
    CHECK(color["e"][0]["e"][1]["b"] == 0.5 && color["e"][0]["e"][1]["i"] == 1 && color["e"][0]["e"][1]["s"] == 0);
    const nlohmann::json turn = chart["lightRotationEventBoxGroups"][0]["e"][0];
    CHECK(turn["f"]["f"] == 2 && turn["f"]["p"] == 1 && turn["f"]["t"] == 2 && turn["a"] == 2 && turn["s"] == 180);
    CHECK(turn["l"][0]["r"] == 90 && turn["l"][0]["e"] == 2);
    CHECK(chart["lightTranslationEventBoxGroups"].empty());
}
