// The song's plan, its lights within the flash limit, the stage and its colours.
#include "testing.hpp"

#include "autochart/background_glow.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/light_director.hpp"
#include "autochart/light_show.hpp"
#include "autochart/song_plan.hpp"
#include "autochart/stage.hpp"
#include "autochart/stage_colors.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <functional>
#include <set>

using namespace autochart;

namespace {

constexpr int framesPerSecond = 100;
constexpr int bandCount = 80;

struct Section {
    int seconds;
    double level;
    // How much louder the high bands are than the low ones.
    double tilt;
};

const Section verse{24, -5.5, -1};
const Section breakdown{24, -9, -2};
const Section chorus{24, -3, 0.5};
const std::vector<Section> songSections{verse, breakdown, chorus, verse, breakdown, chorus};

std::vector<float> musicOf(const std::vector<Section>& sections) {
    std::mt19937 random(3);
    std::uniform_real_distribution<double> noise(-0.3, 0.3);
    std::vector<float> values;
    for (const Section& section : sections) {
        for (int index = 0; index < section.seconds * framesPerSecond * bandCount; index++) {
            const double height = static_cast<double>(index % bandCount) / bandCount - 0.5;
            values.push_back(static_cast<float>(section.level + 2 * section.tilt * height + noise(random)));
        }
    }
    return values;
}

SongPlan planOf(const std::vector<Section>& sections) {
    const std::vector<float> values = musicOf(sections);
    return planSong({values, bandCount, bandCount, framesPerSecond});
}

const SongPart& partAt(const SongPlan& plan, double seconds) {
    return *std::find_if(plan.parts.begin(), plan.parts.end(),
                         [&](const SongPart& part) { return seconds * framesPerSecond < part.endFrame; });
}

using Wish = std::function<LightEvent(int frame, int group)>;

// What the director makes of one wish per light group every few frames.
std::vector<LightEvent> showOf(const SongPlan& plan, int framesBetween, const Wish& wish) {
    LightDirector director(plan, framesPerSecond, 1);
    std::vector<OnsetPeak> peaks;
    for (int frame = 0; frame < plan.parts.back().endFrame; frame += framesBetween) {
        peaks.push_back(OnsetPeak{.frame = frame, .probability = 1});
    }
    for (int frame : director.momentsAmong(peaks, 0.5)) {
        std::vector<LightEvent> wishes;
        for (int group = 0; group < lightGroupCount; group++) {
            wishes.push_back(wish(frame, group));
        }
        director.direct(frame, wishes);
    }
    return director.finish();
}

std::vector<LightEvent> randomShow(const SongPlan& plan, unsigned seed) {
    std::mt19937 random(seed);
    std::uniform_int_distribution<int> values(0, 7);
    return showOf(plan, 4, [&](int frame, int group) { return LightEvent{frame, group, values(random)}; });
}

// What the player sees of a show, frame by frame, worked out without the director's own bookkeeping.
class SeenLights {
public:
    void apply(const LightEvent& event) {
        if (event.type < lightGroupCount) {
            states[event.type] = event;
        }
    }

    // Call it for every frame in order.
    void look(int frame) {
        for (int group = 0; group < lightGroupCount; group++) {
            const std::array<double, 2> levels = levelsOf(states[group], frame);
            const double rise = std::max(levels[0] - seen[group][0], levels[1] - seen[group][1]);
            seen[group] = levels;
            if (rise >= 0.2) {
                risenAt[group] = frame;
            }
        }
    }

    bool roseAt(int frame) const {
        return std::find(risenAt.begin(), risenAt.end(), frame) != risenAt.end();
    }

    // How much of the stage became brighter in either colour from the given frame on.
    int weightRisenSince(int frame) const {
        constexpr std::array<int, lightGroupCount> weights{3, 1, 1, 1, 1};
        int weight = 0;
        for (int group = 0; group < lightGroupCount; group++) {
            weight += weights[group] * static_cast<int>(risenAt[group] >= frame);
        }
        return weight;
    }

private:
    // Of the blue and the red light.
    static std::array<double, 2> levelsOf(const LightEvent& state, int frame) {
        std::array<double, 2> levels{0, 0};
        if (state.value == lightsOff) {
            return levels;
        }
        const double seconds = static_cast<double>(frame - state.frame) / framesPerSecond;
        double level = state.brightness;
        if (lightEffect(state.value) == LightEffect::Flash) {
            level *= 1 + 0.4 * std::exp(-seconds / 0.2);
        }
        if (lightEffect(state.value) == LightEffect::Fade) {
            level *= std::exp(-seconds / 0.4);
        }
        levels[static_cast<std::size_t>(lightColor(state.value))] = level;
        return levels;
    }

    std::array<LightEvent, lightGroupCount> states{};
    std::array<std::array<double, 2>, lightGroupCount> seen{};
    std::array<int, lightGroupCount> risenAt{-1000, -1000, -1000, -1000, -1000};
};

// A slow fade, which theBackgroundOnlyEverFadesSlowly checks.
bool isFadingBackground(const LightEvent& event) {
    return event.type == BackLights && event.value != lightsOff && lightEffect(event.value) == LightEffect::Transition;
}

// Where most of the stage lights up within a tenth of a second.
std::vector<int> stageFlashFrames(const std::vector<LightEvent>& show) {
    constexpr int sameFlashFrames = framesPerSecond / 10;
    SeenLights lights;
    std::vector<int> flashes;
    auto next = show.begin();
    for (int frame = 0; frame <= show.back().frame; frame++) {
        for (; next != show.end() && next->frame == frame; next++) {
            if (!isFadingBackground(*next)) {
                lights.apply(*next);
            }
        }
        lights.look(frame);
        const bool isNew = lights.roseAt(frame) && (flashes.empty() || frame - flashes.back() >= sameFlashFrames);
        if (isNew && lights.weightRisenSince(frame - sameFlashFrames + 1) >= 3) {
            flashes.push_back(frame);
        }
    }
    return flashes;
}

int mostWithinASecond(const std::vector<int>& frames) {
    std::ptrdiff_t most = 0;
    for (auto first = frames.begin(); first != frames.end(); first++) {
        most = std::max(most, std::lower_bound(first, frames.end(), *first + framesPerSecond) - first);
    }
    return static_cast<int>(most);
}

std::set<int> litGroupsAfter(const std::vector<LightEvent>& show, int frame) {
    std::set<int> lit;
    for (const LightEvent& event : show) {
        if (event.frame > frame || event.type >= lightGroupCount) {
            continue;
        }
        lit.erase(event.type);
        if (event.value != lightsOff && event.brightness > 0) {
            lit.insert(event.type);
        }
    }
    return lit;
}

std::vector<int> dropFrames(const SongPlan& plan) {
    std::vector<int> frames;
    for (const SongPart& part : plan.parts) {
        if (part.startsWithDrop) {
            frames.push_back(part.firstFrame);
        }
    }
    return frames;
}

double averageBrightness(const std::vector<LightEvent>& show, const SongPart& part) {
    double sum = 0;
    int count = 0;
    for (const LightEvent& event : show) {
        const bool isInside = event.frame >= part.firstFrame && event.frame < part.endFrame;
        if (isInside && event.type < lightGroupCount && event.value != lightsOff) {
            sum += event.brightness;
            count++;
        }
    }
    return sum / std::max(1, count);
}

nlohmann::json readJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

}

TEST(aSongsPlanFindsItsQuietPartsBuildUpsAndDrops) {
    const SongPlan plan = planOf(songSections);
    CHECK(partAt(plan, 30).kind == PartKind::Quiet);
    CHECK(partAt(plan, 45).kind == PartKind::BuildUp);
    CHECK(partAt(plan, 60).kind == PartKind::Peak && partAt(plan, 60).startsWithDrop);
    CHECK(partAt(plan, 10).kind == PartKind::Steady);
    CHECK(std::abs(partAt(plan, 60).firstFrame - 48 * framesPerSecond) <= 5);

    CHECK(plan.parts.front().firstFrame == 0 && plan.parts.back().endFrame == 144 * framesPerSecond);
    for (std::size_t index = 1; index < plan.parts.size(); index++) {
        CHECK(plan.parts[index].firstFrame == plan.parts[index - 1].endFrame);
    }
}

TEST(repeatedPartsLookTheSame) {
    const SongPlan plan = planOf(songSections);
    CHECK(partAt(plan, 10).look == partAt(plan, 82).look);
    CHECK(partAt(plan, 60).look == partAt(plan, 132).look);

    const Section otherVerse{24, -5.5, 2};
    const SongPlan varied = planOf({verse, breakdown, otherVerse, breakdown, chorus});
    CHECK(partAt(varied, 10).kind == partAt(varied, 60).kind);
    CHECK(partAt(varied, 10).look != partAt(varied, 60).look);
}

TEST(partsBeginWithBars) {
    constexpr int beatFrames = 50;
    constexpr int firstBarBeat = 3;
    std::vector<float> values = musicOf(songSections);
    std::vector<int> beats;
    for (int frame = 0; frame < static_cast<int>(values.size()) / bandCount; frame += beatFrames) {
        beats.push_back(frame);
    }
    // Every bar starts loud and dies away.
    for (std::size_t index = 0; index < values.size(); index++) {
        const std::size_t beat = index / (beatFrames * bandCount);
        const std::size_t place = (beat + beatsPerBar - firstBarBeat) % beatsPerBar;
        values[index] += 1.2f - 0.4f * static_cast<float>(place);
    }
    const SongPlan plan = planSong({values, bandCount, bandCount, framesPerSecond}, beats);
    CHECK(plan.firstBarBeat == firstBarBeat);
    CHECK(plan.parts.size() > 5);
    for (std::size_t index = 1; index < plan.parts.size(); index++) {
        CHECK(plan.parts[index].firstFrame % (beatsPerBar * beatFrames) == firstBarBeat * beatFrames);
        CHECK(plan.parts[index].firstFrame == plan.parts[index - 1].endFrame);
    }
}

TEST(plansCopeWithSilenceAndShortSongs) {
    CHECK(planSong({}).parts.empty());
    CHECK(planOf({{1, -13.8, 0}}).parts.size() == 1);
    const std::vector<float> silence(20 * framesPerSecond * bandCount, -13.8f);
    CHECK(planSong({silence, bandCount, bandCount, framesPerSecond}).parts.size() == 1);
}

TEST(theStageGoesDarkBeforeADropAndLightsUpAtIt) {
    const SongPlan plan = planOf(songSections);
    CHECK(dropFrames(plan).size() == 2);
    const std::vector<LightEvent> show = randomShow(plan, 5);
    for (int drop : dropFrames(plan)) {
        CHECK(litGroupsAfter(show, drop - framesPerSecond).empty());
        CHECK(litGroupsAfter(show, drop - 1).empty());
        // The background needs a second to fade in.
        CHECK(litGroupsAfter(show, drop).size() == drivenGroupCount);
        CHECK(litGroupsAfter(show, drop + framesPerSecond).contains(BackLights));
    }
}

// However much the model wishes for flashes: they would colour the whole view.
TEST(theBackgroundOnlyEverFadesSlowly) {
    const SongPlan plan = planOf(songSections);
    const std::vector<LightEvent> strobe = showOf(plan, 5, [](int frame, int group) {
        const auto color = static_cast<LightColor>(frame / 5 % 2);
        return LightEvent{frame, group, lightValue(color, LightEffect::Flash)};
    });
    std::vector<LightEvent> background;
    std::copy_if(strobe.begin(), strobe.end(), std::back_inserter(background),
                 [](const LightEvent& event) { return event.type == BackLights; });
    CHECK(background.size() > 10 && background.front().frame == 0 && background.front().brightness == 0);
    for (std::size_t index = 1; index < background.size(); index++) {
        const LightEvent& from = background[index - 1];
        const LightEvent& to = background[index];
        const double seconds = static_cast<double>(to.frame - from.frame) / framesPerSecond;
        const bool changesColor = lightColor(from.value) != lightColor(to.value) && from.brightness + to.brightness > 0;
        CHECK(isFadingBackground(to) && seconds > 0);
        CHECK(std::abs(to.brightness - from.brightness) <= 1.3 * seconds);
        CHECK(!changesColor || seconds >= 0.99);
    }
}

TEST(partsLimitWhatTheModelMayDo) {
    const SongPlan plan = planOf(songSections);
    const std::vector<LightEvent> show = randomShow(plan, 5);
    CHECK(averageBrightness(show, partAt(plan, 30)) < averageBrightness(show, partAt(plan, 10)));
    CHECK(averageBrightness(show, partAt(plan, 10)) < averageBrightness(show, partAt(plan, 60)));

    const SongPart& quiet = partAt(plan, 30);
    std::set<int> values;
    for (const LightEvent& event : show) {
        if (event.type < lightGroupCount && event.frame >= quiet.firstFrame && event.frame < quiet.endFrame && event.value != lightsOff) {
            CHECK(lightEffect(event.value) != LightEffect::Flash);
            values.insert(static_cast<int>(lightColor(event.value)));
        }
    }
    CHECK(values.size() == 1);
    CHECK(litGroupsAfter(show, quiet.firstFrame + 5 * framesPerSecond).size() <= 2);
}

TEST(theSecondPairOfColoursIsForPeaks) {
    const SongPlan plan = planOf(songSections);
    bool isOn = false;
    int frame = 0;
    for (const LightEvent& event : randomShow(plan, 5)) {
        CHECK(event.frame >= frame);
        frame = event.frame;
        if (event.type == PeakColors) {
            CHECK(isOn != (event.value == 1));
            isOn = event.value == 1;
        }
        if (event.type < lightGroupCount && event.value != lightsOff && event.brightness > 0) {
            const SongPart& part = partAt(plan, static_cast<double>(event.frame) / framesPerSecond);
            CHECK(isOn == (part.kind == PartKind::Peak));
        }
    }
}

TEST(lightShowsKeepTheFlashLimit) {
    const SongPlan plan = planOf(songSections);
    CHECK(flashLimit.stageFlashes <= 3 && flashLimit.groupFlashes <= 3);
    for (unsigned seed = 0; seed < 20; seed++) {
        CHECK(mostWithinASecond(stageFlashFrames(randomShow(plan, seed))) <= flashLimit.stageFlashes);
    }
    // Everything flashes in changing colours all the time.
    const std::vector<LightEvent> strobe = showOf(plan, 5, [](int frame, int group) {
        const auto color = static_cast<LightColor>(frame / 5 % 2);
        return LightEvent{frame, group, lightValue(color, LightEffect::Flash)};
    });
    CHECK(mostWithinASecond(stageFlashFrames(strobe)) <= flashLimit.stageFlashes);
}

TEST(theFlashCountSeesAStrobe) {
    std::vector<LightEvent> strobe;
    for (int frame = 0; frame < 5 * framesPerSecond; frame += 20) {
        strobe.push_back(LightEvent{frame, BackLights, lightValue(LightColor::Red, LightEffect::On)});
        strobe.push_back(LightEvent{frame + 10, BackLights, lightsOff});
    }
    CHECK(mostWithinASecond(stageFlashFrames(strobe)) == 5);
}

TEST(stagesAreFoundByName) {
    std::set<std::string> environments;
    for (Stage stage : allStages) {
        CHECK(stageNamed(stageName(stage)) == stage);
        environments.insert(environmentName(stage));
    }
    CHECK(environments.size() == allStages.size());
    CHECK(!stageNamed(""));
}

TEST(everyStageFitsSomeSongs) {
    std::set<Stage> chosen;
    for (double pace = 2.5; pace <= 6; pace += 0.25) {
        for (double brightness = -3; brightness <= -0.7; brightness += 0.2) {
            for (double contrast = 1.2; contrast <= 7; contrast += 0.4) {
                chosen.insert(fittingStage({.pace = pace, .brightness = brightness, .contrast = contrast}));
            }
        }
    }
    CHECK(std::ranges::none_of(chosen, hasGroupLights));
    CHECK(std::ssize(chosen) == std::ranges::count_if(allStages, [](Stage stage) { return !hasGroupLights(stage); }));
}

TEST(stageColoursComeFromThePicture) {
    std::vector<Color> pixels(700, Color{0.05, 0.05, 0.05});
    pixels.insert(pixels.end(), 200, Color{0.1, 0.6, 0.2});
    pixels.insert(pixels.end(), 100, Color{0.9, 0.5, 0.1});
    const std::optional<StageColors> colors = colorsOfPicture(pixels);
    CHECK(colors.has_value());
    CHECK(colors->first.green > 0.9 && colors->first.red < 0.4);
    CHECK(colors->second.red > 0.9 && colors->second.blue < 0.4);
    CHECK(!(colors->firstAtPeaks == colors->first) && !(colors->secondAtPeaks == colors->second));
}

TEST(greyPicturesGiveNoStageColours) {
    CHECK(!colorsOfPicture({}));
    CHECK(!colorsOfPicture(std::vector<Color>(100, Color{0.5, 0.5, 0.5})));
    std::vector<Color> withASpeck(1000, Color{0.9, 0.9, 0.9});
    withASpeck.front() = Color{1, 0, 0};
    CHECK(!colorsOfPicture(withASpeck));
}

TEST(picturesOfOneColourStillGiveTwoLights) {
    const std::optional<StageColors> colors = colorsOfPicture(std::vector<Color>(100, Color{0.1, 0.2, 0.8}));
    CHECK(colors.has_value() && !(colors->first == colors->second));
    CHECK(colors->first.blue == 1 && colors->first.red < 0.35);
}

TEST(notesTakeTwoColoursOfThePicture) {
    std::vector<Color> pixels(500, Color{0.8, 0.1, 0.1});
    pixels.insert(pixels.end(), 100, Color{0.8, 0.4, 0.1});
    pixels.insert(pixels.end(), 15, Color{0.1, 0.6, 0.8});
    const HandColors hands = colorsOfPicture(pixels)->hands;
    CHECK(hands.left.red == 1 && hands.left.green < 0.35 && hands.left.blue < 0.35);
    CHECK(hands.right.blue == 1 && hands.right.red < 0.35 && hands.right.green > 0.5);
}

TEST(theStrongestColourIsAlwaysOnTheNotes) {
    const HandColors onBlue = colorsOfPicture(std::vector<Color>(100, Color{0.1, 0.4, 0.7}))->hands;
    CHECK(onBlue.right.blue == 1 && onBlue.right.red < 0.35);
    CHECK(onBlue.left.red == 1);
    const HandColors onOrange = colorsOfPicture(std::vector<Color>(100, Color{0.8, 0.4, 0.1}))->hands;
    CHECK(onOrange.left.red == 1 && onOrange.left.blue < 0.35);
    CHECK(onOrange.right.blue == 1);
}

TEST(everyColourLeavesTheHandsTellableApart) {
    for (int step = 0; step < 60; step++) {
        const double part = (step % 10) / 10.0;
        const std::array<Color, 6> around{Color{1, part, 0},     Color{1 - part, 1, 0}, Color{0, 1, part},
                                          Color{0, 1 - part, 1}, Color{part, 0, 1},     Color{1, 0, 1 - part}};
        const HandColors hands = colorsOfPicture(std::vector<Color>(10, around[step / 10]))->hands;
        const double difference = std::abs(hands.left.red - hands.right.red) + std::abs(hands.left.green - hands.right.green) +
                                  std::abs(hands.left.blue - hands.right.blue);
        CHECK(difference > 1);
    }
}

TEST(levelsCarryTheirStageColoursAndBrightness) {
    const std::filesystem::path folder = "build/test-work/light-level";
    std::filesystem::create_directories(folder);
    const StageColors colors{.first = {1, 0.5, 0},
                             .second = {0, 1, 0.5},
                             .firstAtPeaks = {1, 0, 1},
                             .secondAtPeaks = {0, 0, 1},
                             .hands = {.left = {1, 0, 0.5}, .right = {0, 0.5, 1}}};
    const LevelInfo info{.beatsPerMinute = 60, .stage = Stage::Kaleidoscope, .stageColors = colors};
    const std::vector<LightEvent> lights{{50, PeakColors, 1}, {100, BackLights, 5, 0.5}};
    writeLevelFiles(folder, info, {DifficultyChart{.difficulty = Difficulty::Hard}}, lights);

    const nlohmann::json written = readJson(folder / "Info.dat");
    CHECK(written["_environmentName"] == "KaleidoscopeEnvironment");
    const nlohmann::json scheme = written["_colorSchemes"][0]["colorScheme"];
    CHECK(scheme["environmentColor0"]["g"] == 0.5 && scheme["environmentColor1"]["g"] == 1);
    CHECK(scheme["environmentColor0Boost"]["b"] == 1 && scheme["environmentColor1Boost"]["g"] == 0);
    CHECK(scheme["saberAColor"]["b"] == 0.5 && scheme["saberBColor"]["g"] == 0.5);
    CHECK(written["_difficultyBeatmapSets"][0]["_difficultyBeatmaps"][0]["_beatmapColorSchemeIdx"] == 0);

    const nlohmann::json chart = readJson(folder / "HardStandard.dat");
    CHECK(chart["colorBoostBeatmapEvents"].size() == 1);
    CHECK(chart["colorBoostBeatmapEvents"][0]["b"] == 0.5 && chart["colorBoostBeatmapEvents"][0]["o"] == true);
    CHECK(chart["basicBeatmapEvents"].size() == 1);
    CHECK(chart["basicBeatmapEvents"][0]["f"] == 0.5 && chart["basicBeatmapEvents"][0]["i"] == 5);
}
