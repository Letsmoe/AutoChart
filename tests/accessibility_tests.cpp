// Runs with the real model files from the project root.
#include "testing.hpp"

#include "autochart/accessibility.hpp"
#include "autochart/chart_model.hpp"
#include "autochart/extra_rules.hpp"
#include "autochart/playability.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <iostream>
#include <numbers>
#include <random>

using namespace autochart;

namespace {

constexpr double chartSeconds = 60;
constexpr double framesPerSecond = 100;
constexpr double beatsPerSecond = 2;

// Clicks on a 0.25 s grid over a quiet tone, loudest on the beats.
StereoAudio rhythm() {
    constexpr int sampleRate = 44100;
    StereoAudio audio{.sampleRate = sampleRate, .channelCount = 2, .left = {}, .right = {}};
    std::mt19937 random(11);
    std::uniform_real_distribution<float> noise(-0.8f, 0.8f);
    for (int index = 0; index < static_cast<int>(chartSeconds * sampleRate); index++) {
        float sample = 0.05f * static_cast<float>(std::sin(2 * std::numbers::pi * 220 * index / sampleRate));
        const int sinceClick = index % (sampleRate / 4);
        if (sinceClick < sampleRate / 50) {
            sample += noise(random) * (1 - sinceClick / (sampleRate / 50.0f));
        }
        audio.left.push_back(sample);
        audio.right.push_back(sample);
    }
    return audio;
}

double secondsOf(int frame) {
    return frame / framesPerSecond;
}

void addNote(LevelObjects& level, int frame, Hand hand, const std::optional<Note>& note) {
    if (note) {
        level.notes.push_back({.seconds = secondsOf(frame), .beat = secondsOf(frame) * beatsPerSecond, .hand = hand, .note = *note});
    }
}

const Note& noteOf(const Instant& instant, Hand hand) {
    if (hand == Hand::Left) {
        return *instant.left;
    }
    return *instant.right;
}

LevelObjects objectsOf(const ModelChart& chart) {
    LevelObjects level;
    for (const Instant& instant : chart.instants) {
        addNote(level, instant.frame, Hand::Left, instant.left);
        addNote(level, instant.frame, Hand::Right, instant.right);
    }
    for (const Arc& arc : chart.extras.arcs) {
        const Instant& head = chart.instants[arc.head];
        const Instant& tail = chart.instants[arc.tail];
        level.sliders.push_back({.isChain = false,
                                 .hand = arc.hand,
                                 .headSeconds = secondsOf(head.frame),
                                 .tailSeconds = secondsOf(tail.frame),
                                 .head = noteOf(head, arc.hand),
                                 .tail = noteOf(tail, arc.hand)});
    }
    for (const Chain& chain : chart.extras.chains) {
        const Instant& instant = chart.instants[chain.instant];
        const Note& head = noteOf(instant, chain.hand);
        level.sliders.push_back({.isChain = true,
                                 .hand = chain.hand,
                                 .headSeconds = secondsOf(instant.frame),
                                 .tailSeconds = secondsOf(instant.frame) + 0.02,
                                 .head = head,
                                 .tail = chainTail(head, chain.cells)});
    }
    for (const Bomb& bomb : chart.extras.bombs) {
        level.bombs.push_back({.seconds = secondsOf(bomb.frame), .column = bomb.column, .row = bomb.row});
    }
    for (const Wall& wall : chart.extras.walls) {
        level.walls.push_back({.seconds = secondsOf(wall.frame),
                               .duration = wall.seconds,
                               .column = wall.column,
                               .row = wall.row,
                               .width = wall.width,
                               .height = wall.height});
    }
    return level;
}

// One chart per difficulty, generated once.
const std::vector<LevelObjects>& generatedLevels() {
    static const std::vector<LevelObjects> levels = [] {
        const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
        const CancellationToken cancellation;
        GenerationContext context{cancellation, [](const std::string&, double) {}, {}};
        const SongCharts charts = model->generate(rhythm(), {{allDifficulties.begin(), allDifficulties.end()}, {}, 5}, context);
        std::vector<LevelObjects> objects;
        for (const ModelChart& chart : charts.charts) {
            objects.push_back(objectsOf(chart));
        }
        return objects;
    }();
    return levels;
}

std::vector<AccessibleOptions> allOptions() {
    std::vector<AccessibleOptions> combinations;
    for (const std::optional<Hand> oneHand : {std::optional<Hand>(), std::optional(Hand::Left), std::optional(Hand::Right)}) {
        for (const bool isSeated : {false, true}) {
            combinations.push_back({.oneHand = oneHand, .isSeated = isSeated, .isWithoutCrouching = false});
            combinations.push_back({.oneHand = oneHand, .isSeated = isSeated, .isWithoutCrouching = true});
        }
    }
    return combinations;
}

struct Cut {
    double seconds = 0;
    Hand hand = Hand::Left;
    Note note;
};

// In time order.
std::vector<Cut> cutsOf(const LevelObjects& level, const AdaptedLevel& adapted) {
    std::vector<Cut> cuts;
    for (std::size_t index = 0; index < level.notes.size(); index++) {
        if (adapted.notes[index]) {
            cuts.push_back({level.notes[index].seconds, adapted.notes[index]->hand, adapted.notes[index]->note});
        }
    }
    std::ranges::stable_sort(cuts, {}, &Cut::seconds);
    return cuts;
}

double longestGap(const std::vector<Cut>& cuts) {
    double gap = 0;
    for (std::size_t index = 1; index < cuts.size(); index++) {
        gap = std::max(gap, cuts[index].seconds - cuts[index - 1].seconds);
    }
    return gap;
}

int directionDegrees(int direction) {
    constexpr std::array<int, 8> degrees{90, 270, 180, 0, 135, 45, 225, 315};
    return degrees[direction];
}

// Cuts that do not go back the way the same hand came, give or take a quarter turn.
int parityBreaks(const std::vector<Cut>& cuts) {
    std::array<int, 2> last{Any, Any};
    int breaks = 0;
    for (const Cut& cut : cuts) {
        int& previous = last[static_cast<std::size_t>(cut.hand)];
        int direction = cut.note.direction;
        if (direction == Any && previous != Any) {
            direction = oppositeDirection(previous);
        }
        if (direction != Any && previous != Any) {
            const int difference = std::abs(directionDegrees(direction) - directionDegrees(oppositeDirection(previous)));
            breaks += std::min(difference, 360 - difference) > 90;
        }
        previous = direction;
    }
    return breaks;
}

int mostCutsInASecond(const std::vector<Cut>& cuts) {
    std::size_t most = 0;
    for (std::size_t first = 0; first < cuts.size(); first++) {
        std::size_t end = first;
        while (end < cuts.size() && cuts[end].seconds - cuts[first].seconds < 0.999) {
            end++;
        }
        most = std::max(most, end - first);
    }
    return static_cast<int>(most);
}

double shortestGap(const std::vector<Cut>& cuts) {
    double gap = chartSeconds;
    for (std::size_t index = 1; index < cuts.size(); index++) {
        gap = std::min(gap, cuts[index].seconds - cuts[index - 1].seconds);
    }
    return gap;
}

// The largest distance of a note from the point between the hands at rest, in cells.
double largestReach(const std::vector<Cut>& cuts) {
    double reach = 0;
    for (const Cut& cut : cuts) {
        reach = std::max(reach, std::hypot(cut.note.column - 1.5, cut.note.row - 0.5));
    }
    return reach;
}

void report(Difficulty difficulty, const std::string& name, const std::vector<Cut>& cuts) {
    std::cout << std::format(
        "     {:<10} {:<22} {:4} notes {:5.2f}/s, most {} in 1 s, longest gap {:5.2f} s, {} parity breaks, reach {:.2f}\n",
        difficultyName(difficulty), name, cuts.size(), cuts.size() / chartSeconds, mostCutsInASecond(cuts), longestGap(cuts),
        parityBreaks(cuts), largestReach(cuts));
}

const Note left{.column = 1, .row = 0, .direction = Down};
const Note right{.column = 2, .row = 0, .direction = Down};

PlayNote noteAtSeconds(double seconds, Hand hand, const Note& note) {
    return {.seconds = seconds, .beat = seconds * beatsPerSecond, .hand = hand, .note = note};
}

PlayWall wallAt(int column, int row, int width, int height) {
    return {.seconds = 1, .duration = 1, .column = column, .row = row, .width = width, .height = height};
}

}

TEST(oneHandedGeneratedLevelsStayPlayable) {
    constexpr std::array<double, 5> minGaps{0.5, 0.36, 0.24, 0.2, 0.16};
    constexpr std::array<int, 5> maxPerSecond{2, 2, 3, 4, 5};
    for (const Difficulty difficulty : allDifficulties) {
        const auto index = static_cast<std::size_t>(difficulty);
        const LevelObjects& level = generatedLevels()[index];
        const std::vector<Cut> original = cutsOf(level, adaptLevel(level, {}, difficulty));
        report(difficulty, "original", original);
        for (const AccessibleOptions& options : allOptions()) {
            if (!options.oneHand) {
                continue;
            }
            const std::vector<Cut> cuts = cutsOf(level, adaptLevel(level, options, difficulty));
            report(difficulty, optionsText(options), cuts);
            CHECK(cuts.size() > 10);
            CHECK(std::ranges::all_of(cuts, [&](const Cut& cut) { return cut.hand == *options.oneHand; }));
            CHECK(shortestGap(cuts) > minGaps[index] - 0.001);
            CHECK(mostCutsInASecond(cuts) <= maxPerSecond[index]);
            CHECK(longestGap(cuts) <= longestGap(original) + 1);
            CHECK(parityBreaks(cuts) == 0);
        }
    }
}

TEST(seatedGeneratedLevelsStayWithinReach) {
    for (const Difficulty difficulty : allDifficulties) {
        const LevelObjects& level = generatedLevels()[static_cast<std::size_t>(difficulty)];
        const std::vector<Cut> original = cutsOf(level, adaptLevel(level, {}, difficulty));
        const std::vector<Cut> cuts = cutsOf(level, adaptLevel(level, {.oneHand = {}, .isSeated = true}, difficulty));
        report(difficulty, "seated", cuts);
        CHECK(std::ranges::all_of(cuts, [](const Cut& cut) { return cut.note.row <= 1; }));
        CHECK(cuts.size() * 10 >= original.size() * 9);
        CHECK(parityBreaks(cuts) <= parityBreaks(original) + static_cast<int>(original.size() - cuts.size()));
        CHECK(longestGap(cuts) <= longestGap(original) + 0.5);
    }
}

TEST(everyCombinationKeepsNotesBombsAndWallsSensible) {
    for (const Difficulty difficulty : allDifficulties) {
        const LevelObjects& level = generatedLevels()[static_cast<std::size_t>(difficulty)];
        for (const AccessibleOptions& options : allOptions()) {
            const AdaptedLevel adapted = adaptLevel(level, options, difficulty);
            CHECK(adapted.notes.size() == level.notes.size());
            CHECK(adapted.sliders.size() == level.sliders.size());
            for (std::size_t index = 0; index < level.walls.size(); index++) {
                const PlayWall& wall = level.walls[index];
                const bool isSideWall = wall.column > 2 || wall.column + wall.width <= 1;
                CHECK(!isSideWall || adapted.walls[index]);
                CHECK(!options.isSeated || isSideWall || !adapted.walls[index]);
            }
            for (const std::optional<AdaptedSlider>& slider : adapted.sliders) {
                CHECK(!slider || !options.oneHand || slider->hand == *options.oneHand);
                CHECK(!slider || !options.isSeated || (slider->head.row <= 1 && slider->tail.row <= 1));
            }
            for (std::size_t index = 0; index < level.bombs.size(); index++) {
                CHECK(options.changesNotes() || adapted.bombs[index]);
            }
        }
    }
}

TEST(withoutSwitchesNothingChanges) {
    const LevelObjects& level = generatedLevels()[static_cast<std::size_t>(Difficulty::ExpertPlus)];
    const AdaptedLevel adapted = adaptLevel(level, {}, Difficulty::ExpertPlus);
    for (std::size_t index = 0; index < level.notes.size(); index++) {
        CHECK(adapted.notes[index] && adapted.notes[index]->note == level.notes[index].note);
        CHECK(adapted.notes[index]->hand == level.notes[index].hand);
    }
    CHECK(std::ranges::count(adapted.walls, false) == 0);
    CHECK(std::ranges::count(adapted.bombs, false) == 0);
    CHECK(std::ranges::all_of(adapted.sliders, [](const auto& slider) { return slider.has_value(); }));
}

TEST(noCrouchingOnlyRemovesWallsOverTheHead) {
    LevelObjects level;
    level.walls = {wallAt(1, 2, 2, 3), wallAt(0, 2, 1, 3), wallAt(1, 0, 1, 5), wallAt(0, 0, 4, 1), wallAt(3, 0, 1, 5), wallAt(0, 1, 4, 2)};
    const AdaptedLevel standing = adaptLevel(level, {.oneHand = {}, .isSeated = false, .isWithoutCrouching = true}, Difficulty::Expert);
    CHECK((standing.walls == std::vector<bool>{false, true, true, true, true, false}));
    const AdaptedLevel seated = adaptLevel(level, {.oneHand = {}, .isSeated = true}, Difficulty::Expert);
    CHECK((seated.walls == std::vector<bool>{false, true, false, false, true, false}));
}

TEST(oneHandKeepsTheBeatsAndMirrorsTheOtherHand) {
    LevelObjects level;
    level.notes = {noteAtSeconds(1, Hand::Left, left), noteAtSeconds(1.25, Hand::Left, left), noteAtSeconds(1.5, Hand::Left, left),
                   noteAtSeconds(1.5, Hand::Right, right)};
    const AdaptedLevel adapted = adaptLevel(level, {.oneHand = Hand::Right}, Difficulty::Easy);
    CHECK(adapted.notes[0] && adapted.notes[0]->hand == Hand::Right);
    CHECK((adapted.notes[0]->note == Note{.column = 2, .row = 0, .direction = Down}));
    CHECK(!adapted.notes[1] && !adapted.notes[2]);
    CHECK(adapted.notes[3] && adapted.notes[3]->note.direction == Up);
    CHECK(adapted.notes[0]->secondsToNext == 0.5);
}

TEST(seatedStacksBecomeOneNoteAndChainsStayInReach) {
    LevelObjects level;
    const Note middle{.column = 2, .row = 1, .direction = Up};
    const Note top{.column = 2, .row = 2, .direction = Up};
    level.notes = {noteAtSeconds(1, Hand::Right, middle), noteAtSeconds(1, Hand::Right, top), noteAtSeconds(2, Hand::Right, middle)};
    level.sliders = {{.isChain = true,
                      .hand = Hand::Right,
                      .headSeconds = 2,
                      .tailSeconds = 2.02,
                      .head = middle,
                      .tail = {.column = 2, .row = 2, .direction = Up}}};
    const AdaptedLevel adapted = adaptLevel(level, {.oneHand = {}, .isSeated = true}, Difficulty::Expert);
    CHECK(adapted.notes[0] && !adapted.notes[1]);
    CHECK(adapted.notes[2] && adapted.notes[2]->note.row == 0 && adapted.notes[2]->isChainHead);
    CHECK(adapted.sliders[0] && adapted.sliders[0]->tail.row == 1);
}

TEST(anArcFollowsItsNotesAndGoesWhenAnotherNoteComesBetween) {
    LevelObjects level;
    level.notes = {noteAtSeconds(1, Hand::Left, left), noteAtSeconds(2, Hand::Right, right), noteAtSeconds(3, Hand::Left, left)};
    level.sliders = {{.isChain = false, .hand = Hand::Left, .headSeconds = 1, .tailSeconds = 3, .head = left, .tail = left}};
    CHECK(!adaptLevel(level, {.oneHand = Hand::Left}, Difficulty::Expert).sliders[0]);

    level.notes.erase(level.notes.begin() + 1);
    const AdaptedLevel adapted = adaptLevel(level, {.oneHand = Hand::Right}, Difficulty::Expert);
    CHECK(adapted.sliders[0] && adapted.sliders[0]->hand == Hand::Right);
    CHECK(adapted.sliders[0]->tail == adapted.notes[1]->note);
    CHECK(adapted.notes[0]->isArcHead && adapted.notes[1]->isArcTail);
}

TEST(bombsInTheNewPathGoAway) {
    LevelObjects level;
    level.notes = {noteAtSeconds(1, Hand::Left, left)};
    level.bombs = {{.seconds = 1, .column = 2, .row = 0}, {.seconds = 3, .column = 2, .row = 0}};
    const AdaptedLevel adapted = adaptLevel(level, {.oneHand = Hand::Right}, Difficulty::Expert);
    CHECK((adapted.bombs == std::vector<bool>{false, true}));
}

TEST(accessibleOptionsAreRemembered) {
    for (const AccessibleOptions& options : allOptions()) {
        CHECK(optionsNamed(optionsText(options)) == options);
    }
    CHECK(!optionsNamed("").any());
}
