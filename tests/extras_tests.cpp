#include "autochart/extra_rules.hpp"
#include "autochart/level_writer.hpp"
#include "model/event_sampler.hpp"
#include "testing.hpp"

#include <nlohmann/json.hpp>

#include <fstream>

using namespace autochart;

namespace {

constexpr int framesPerSecond = 100;

// Left cuts down in column 1, one second apart; the right one cuts once.
std::vector<Instant> someInstants() {
    const Note down{.column = 1, .row = 2, .direction = Down};
    return {
        Instant{.frame = 200, .left = down, .right = {}},
        Instant{.frame = 300, .left = down, .right = Note{.column = 3, .row = 0, .direction = Right}},
        Instant{.frame = 310, .left = down, .right = {}},
    };
}

nlohmann::json readJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

}

TEST(arcsJoinCloseNotesOfOneHand) {
    const std::vector<Instant> instants = someInstants();
    ExtraRules rules(instants, framesPerSecond);
    CHECK(rules.allowsArc(0, Hand::Left, 100));
    CHECK(!rules.allowsArc(0, Hand::Left, 99));
    CHECK(!rules.allowsArc(0, Hand::Right, 100));
    CHECK(!rules.allowsArc(1, Hand::Right, 100));
    rules.addArc(0, Hand::Left);
    CHECK((rules.extras().arcs == std::vector<Arc>{{Hand::Left, 0, 1}}));
}

TEST(chainsNeedRoomAndTime) {
    const std::vector<Instant> instants = someInstants();
    ExtraRules rules(instants, framesPerSecond);
    CHECK(rules.allowsChain(0, Hand::Left, 2));
    CHECK(!rules.allowsChain(1, Hand::Left, 1));
    CHECK(!rules.allowsChain(1, Hand::Right, 1));
    rules.addArc(0, Hand::Left);
    CHECK(!rules.allowsChain(0, Hand::Left, 2));

    const Note dot{.column = 1, .row = 1, .direction = Any};
    const std::vector<Instant> dots{Instant{.frame = 200, .left = dot, .right = {}}};
    CHECK(!ExtraRules(dots, framesPerSecond).allowsChain(0, Hand::Left, 1));
    CHECK((chainTail({.column = 0, .row = 0, .direction = UpRight}, 2) == Note{.column = 2, .row = 2, .direction = UpRight}));
}

TEST(bombsStayOffTheSabersPath) {
    const std::vector<Instant> instants = someInstants();
    ExtraRules rules(instants, framesPerSecond);
    CHECK(!rules.allowsBomb(200, 1, 0));
    CHECK(!rules.allowsBomb(215, 1, 1));
    CHECK(rules.allowsBomb(200, 0, 0));
    CHECK(rules.allowsBomb(250, 1, 2));
    rules.addArc(0, Hand::Left);
    CHECK(!rules.allowsBomb(250, 1, 2));
}

TEST(wallsLeaveNotesFreeAndThePlayerRoom) {
    const std::vector<Instant> instants = someInstants();
    ExtraRules rules(instants, framesPerSecond);
    CHECK(rules.allowsWall(210, Hand::Left, WallKind::Full, 1));
    CHECK(!rules.allowsWall(180, Hand::Left, WallKind::Lean, 0.4));
    CHECK(rules.allowsWall(220, Hand::Left, WallKind::Lean, 0.4));
    CHECK(!rules.allowsWall(280, Hand::Right, WallKind::Full, 0.4));
    CHECK(rules.allowsWall(280, Hand::Right, WallKind::High, 0.4));

    rules.addWall(220, Hand::Left, WallKind::Lean, 0.4);
    CHECK(!rules.allowsWall(250, Hand::Left, WallKind::High, 0.1));
    CHECK(!rules.allowsWall(262, Hand::Right, WallKind::Lean, 0.03));
    CHECK(!rules.allowsBomb(240, 0, 1));
}

TEST(choicesFollowScoresPermissionsAndEarlierChoices) {
    // Two slots of two choices; taking the first one's choice 1 all but forces the second one's.
    EventSpec spec{.temperature = 1, .slotChoices = {2, 2}, .interactions = std::vector<float>(16)};
    spec.interactions[1 * 4 + 3] = 100;
    EventSampler sampler(spec, 1);
    const std::vector<float> scores{0, 50, 50, 0};
    std::vector<int> taken;
    const auto everything = [](int, int) { return true; };
    CHECK((sampler.sample(scores, everything, [&](int slot, int) { taken.push_back(slot); }) == std::vector<int>{1, 1}));
    CHECK((taken == std::vector<int>{0, 1}));
    const auto notTheFirst = [](int slot, int) { return slot != 0; };
    CHECK((sampler.sample(scores, notTheFirst, [](int, int) {}) == std::vector<int>{0, 0}));
}

TEST(favouredSlotsAreTakenMoreOften) {
    const EventSpec spec{.temperature = 1, .slotChoices = {2, 3}, .interactions = std::vector<float>(25)};
    const auto timesTaken = [&spec](float favour) {
        EventSampler sampler(spec, 1);
        sampler.favour(1, favour);
        std::array<int, 2> taken{};
        for (int moment = 0; moment < 200; moment++) {
            sampler.sample(std::vector<float>(5), [](int, int) { return true; }, [&](int slot, int) { taken[slot]++; });
        }
        return taken;
    };
    CHECK(timesTaken(-4)[1] < timesTaken(0)[1]);
    CHECK(timesTaken(0)[1] < timesTaken(4)[1]);
    CHECK(timesTaken(-4)[0] == timesTaken(4)[0]);
}

TEST(switchesSurviveBeingWrittenDown) {
    const ExtraSwitches some{.arcs = true, .chains = false, .bombs = true, .walls = true, .lights = false};
    CHECK(switchedOff(some) == "chains lights");
    CHECK(switchesWithout("chains lights") == some);
    CHECK(switchesWithout("") == ExtraSwitches{});
    CHECK((bothOn(some, ExtraSwitches{.bombs = false}) == ExtraSwitches{.chains = false, .bombs = false, .lights = false}));
}

TEST(extrasAreWrittenAtTheirTimes) {
    const std::filesystem::path folder = "build/test-work/extras";
    std::filesystem::create_directories(folder);
    const DifficultyChart chart{
        .difficulty = Difficulty::Hard,
        .instants = someInstants(),
        .instantBeats = {4, 6, 6.2},
        .extras = {.arcs = {{Hand::Left, 0, 1}},
                   .chains = {{Hand::Left, 1, 1}},
                   .bombs = {{250, 2, 1}},
                   .walls = {wallOf(400, Hand::Right, WallKind::Lean, 0.5)}},
    };
    writeLevelFiles(folder, LevelInfo{.beatsPerMinute = 120}, {chart}, {LightEvent{150, 4, 5}});

    const nlohmann::json level = readJson(folder / "HardStandard.dat");
    const nlohmann::json arc = level["sliders"][0];
    CHECK(arc["b"] == 4 && arc["tb"] == 6 && arc["c"] == 0 && arc["x"] == 1 && arc["ty"] == 2);
    const nlohmann::json chain = level["burstSliders"][0];
    CHECK(chain["b"] == 6 && chain["tb"] > 6 && chain["y"] == 2 && chain["ty"] == 1);
    CHECK((level["bombNotes"][0] == nlohmann::json{{"b", 5}, {"x", 2}, {"y", 1}}));
    CHECK((level["obstacles"][0] == nlohmann::json{{"b", 8}, {"d", 1}, {"x", 2}, {"y", 0}, {"w", 2}, {"h", 5}}));
    CHECK((level["basicBeatmapEvents"][0] == nlohmann::json{{"b", 3}, {"et", 4}, {"i", 5}, {"f", 1}}));
}
