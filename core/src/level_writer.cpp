#include "autochart/level_writer.hpp"

#include "autochart/audio.hpp"
#include "autochart/density.hpp"
#include "autochart/errors.hpp"
#include "autochart/extra_rules.hpp"
#include "autochart/lights_json.hpp"
#include "autochart/path_text.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <string_view>
#include <utility>

namespace autochart {
namespace {

using Json = nlohmann::ordered_json;

// The game's normal bend of an arc at its ends.
constexpr double arcCurvature = 1;
// As most maps make them.
constexpr double chainSeconds = 0.02;
constexpr int chainSlices = 5;

// The game's default colour.
constexpr Color wallColor{1, 0.188, 0.188};

std::string difficultyFileName(Difficulty difficulty) {
    return std::string(difficultyName(difficulty)) + "Standard.dat";
}

int difficultyRank(Difficulty difficulty) {
    return static_cast<int>(difficulty) * 2 + 1;
}

void addColorNote(Json& colorNotes, const std::optional<Note>& note, Hand hand, double beat) {
    if (!note) {
        return;
    }
    colorNotes.push_back(Json{
        {"b", beat},
        {"x", note->column},
        {"y", note->row},
        {"c", static_cast<int>(hand)},
        {"d", note->direction},
        {"a", 0},
    });
}

const Note& noteAt(const DifficultyChart& chart, std::size_t instant, Hand hand) {
    if (hand == Hand::Left) {
        return *chart.instants[instant].left;
    }
    return *chart.instants[instant].right;
}

Json colorNotesJson(const DifficultyChart& chart) {
    Json colorNotes = Json::array();
    for (std::size_t index = 0; index < chart.instants.size(); index++) {
        addColorNote(colorNotes, chart.instants[index].left, Hand::Left, chart.instantBeats[index]);
        addColorNote(colorNotes, chart.instants[index].right, Hand::Right, chart.instantBeats[index]);
    }
    return colorNotes;
}

Json arcsJson(const DifficultyChart& chart) {
    Json arcs = Json::array();
    for (const Arc& arc : chart.extras.arcs) {
        const Note& head = noteAt(chart, arc.head, arc.hand);
        const Note& tail = noteAt(chart, arc.tail, arc.hand);
        arcs.push_back(Json{
            {"b", chart.instantBeats[arc.head]},
            {"c", static_cast<int>(arc.hand)},
            {"x", head.column},
            {"y", head.row},
            {"d", head.direction},
            {"mu", arcCurvature},
            {"tb", chart.instantBeats[arc.tail]},
            {"tx", tail.column},
            {"ty", tail.row},
            {"tc", tail.direction},
            {"tmu", arcCurvature},
            {"m", 0},
        });
    }
    return arcs;
}

Json chainsJson(const DifficultyChart& chart, double beatsPerSecond) {
    Json chains = Json::array();
    for (const Chain& chain : chart.extras.chains) {
        const Note& head = noteAt(chart, chain.instant, chain.hand);
        const Note tail = chainTail(head, chain.cells);
        const double beat = chart.instantBeats[chain.instant];
        chains.push_back(Json{
            {"b", beat},
            {"c", static_cast<int>(chain.hand)},
            {"x", head.column},
            {"y", head.row},
            {"d", head.direction},
            {"tb", beat + chainSeconds * beatsPerSecond},
            {"tx", tail.column},
            {"ty", tail.row},
            {"sc", chainSlices},
            {"s", 1},
        });
    }
    return chains;
}

Json bombsJson(const DifficultyChart& chart, double beatsPerFrame) {
    Json bombs = Json::array();
    for (const Bomb& bomb : chart.extras.bombs) {
        bombs.push_back(Json{{"b", bomb.frame * beatsPerFrame}, {"x", bomb.column}, {"y", bomb.row}});
    }
    return bombs;
}

Json wallsJson(const DifficultyChart& chart, double beatsPerFrame, double beatsPerSecond) {
    Json walls = Json::array();
    for (const Wall& wall : chart.extras.walls) {
        walls.push_back(Json{
            {"b", wall.frame * beatsPerFrame},
            {"d", wall.seconds * beatsPerSecond},
            {"x", wall.column},
            {"y", wall.row},
            {"w", wall.width},
            {"h", wall.height},
        });
    }
    return walls;
}

Json colorJson(const Color& color) {
    return Json{{"r", color.red}, {"g", color.green}, {"b", color.blue}, {"a", 1}};
}

// Walls keep the game's usual colour, which some stages would replace by their own.
Json colorSchemeJson(const StageColors& colors) {
    const HandColors hands = handColors(colors);
    return Json{
        {"useOverride", true},
        {"colorScheme",
         {{"colorSchemeId", "AutoChart"},
          {"saberAColor", colorJson(hands.left)},
          {"saberBColor", colorJson(hands.right)},
          {"environmentColor0", colorJson(colors.first)},
          {"environmentColor1", colorJson(colors.second)},
          {"obstaclesColor", colorJson(wallColor)},
          {"environmentColor0Boost", colorJson(colors.firstAtPeaks)},
          {"environmentColor1Boost", colorJson(colors.secondAtPeaks)}}},
    };
}

Json difficultyJson(const DifficultyChart& chart, const LevelInfo& info, const Json& lights) {
    const double beatsPerSecond = info.beatsPerMinute / 60;
    const double beatsPerFrame = beatsPerSecond / info.framesPerSecond;
    return Json{
        {"version", "3.3.0"},
        {"bpmEvents", Json::array()},
        {"rotationEvents", Json::array()},
        {"colorNotes", colorNotesJson(chart)},
        {"bombNotes", bombsJson(chart, beatsPerFrame)},
        {"obstacles", wallsJson(chart, beatsPerFrame, beatsPerSecond)},
        {"sliders", arcsJson(chart)},
        {"burstSliders", chainsJson(chart, beatsPerSecond)},
        {"waypoints", Json::array()},
        {"basicBeatmapEvents", lights.at("events")},
        {"colorBoostBeatmapEvents", lights.at("colorChanges")},
        {"lightColorEventBoxGroups", lights.at("colors")},
        {"lightRotationEventBoxGroups", lights.at("turns")},
        {"lightTranslationEventBoxGroups", lights.at("moves")},
        {"basicEventTypesWithKeywords", Json{{"d", Json::array()}}},
        {"useNormalEventsAsCompatibleEvents", true},
    };
}

// The name that a song browser shows in place of the difficulty's, where that says too little.
bool needsLabel(const DifficultyChart& chart, double density) {
    constexpr double nearUsual = 0.1;
    return std::abs(usualDensity(chart.difficulty) - density) >= nearUsual;
}

Json densityJson(const DifficultyChart& chart, double density) {
    Json data{{"_autoChartDensity", density}};
    if (needsLabel(chart, density)) {
        data["_difficultyLabel"] = densityText(density);
    }
    return data;
}

double jumpSpeedOf(const DifficultyChart& chart) {
    if (chart.instantsPerSecond) {
        return noteJumpSpeedAt(*chart.instantsPerSecond);
    }
    return noteJumpSpeed(chart.difficulty);
}

Json difficultyBeatmapJson(const DifficultyChart& chart) {
    Json beatmap{
        {"_difficulty", difficultyName(chart.difficulty)},
        {"_difficultyRank", difficultyRank(chart.difficulty)},
        {"_beatmapFilename", difficultyFileName(chart.difficulty)},
        {"_noteJumpMovementSpeed", jumpSpeedOf(chart)},
        {"_noteJumpStartBeatOffset", 0},
        {"_beatmapColorSchemeIdx", 0},
        {"_environmentNameIdx", 0},
    };
    if (chart.instantsPerSecond) {
        beatmap["_customData"] = densityJson(chart, *chart.instantsPerSecond);
    }
    return beatmap;
}

Json infoJson(const LevelInfo& info, const std::vector<DifficultyChart>& charts) {
    Json difficultyBeatmaps = Json::array();
    for (const DifficultyChart& chart : charts) {
        difficultyBeatmaps.push_back(difficultyBeatmapJson(chart));
    }
    const double previewDuration = std::min(10.0, info.songDurationSeconds);
    return Json{
        {"_version", "2.1.0"},
        {"_songName", info.songName},
        {"_songSubName", info.songSubName},
        {"_songAuthorName", info.songAuthorName},
        {"_levelAuthorName", info.levelAuthorName},
        {"_beatsPerMinute", info.beatsPerMinute},
        {"_shuffle", 0},
        {"_shufflePeriod", 0.5},
        {"_previewStartTime", previewStart(info.songDurationSeconds, previewDuration)},
        {"_previewDuration", previewDuration},
        {"_songFilename", info.songFileName},
        {"_coverImageFilename", info.coverFileName},
        {"_environmentName", environmentName(info.stage)},
        {"_allDirectionsEnvironmentName", "GlassDesertEnvironment"},
        {"_environmentNames", Json::array({environmentName(info.stage)})},
        {"_colorSchemes", Json::array({colorSchemeJson(info.stageColors)})},
        {"_songTimeOffset", 0},
        {"_difficultyBeatmapSets",
         Json::array({Json{{"_beatmapCharacteristicName", "Standard"}, {"_difficultyBeatmaps", difficultyBeatmaps}}})},
        {"_customData", Json{{"_autoChartSeed", info.chartSeed}}},
    };
}

void writeJson(const std::filesystem::path& path, const Json& content) {
    std::ofstream file(path, std::ios::binary);
    // Song names come from file names, which need not be valid UTF-8.
    file << content.dump(-1, ' ', false, Json::error_handler_t::replace);
    file.close();
    if (!file) {
        throw UserError("Could not write the level. The storage may be full.");
    }
}

void writeLevelFiles(const std::filesystem::path& folder, const LevelInfo& info, const std::vector<DifficultyChart>& charts,
                     const Json& lights) {
    for (const DifficultyChart& chart : charts) {
        writeJson(folder / difficultyFileName(chart.difficulty), difficultyJson(chart, info, lights));
    }
    writeJson(folder / "Info.dat", infoJson(info, charts));
}

bool isContinuationByte(char byte) {
    return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
}

}

double noteJumpSpeed(Difficulty difficulty) {
    constexpr std::array<double, 5> speeds{10, 10, 12, 15, 17};
    return speeds[static_cast<std::size_t>(difficulty)];
}

double noteJumpSpeedAt(double density) {
    std::vector<DensityPoint> points;
    for (Difficulty difficulty : allDifficulties) {
        points.push_back({.density = usualDensity(difficulty), .value = noteJumpSpeed(difficulty)});
    }
    points.push_back({.density = maxDensity, .value = 21});
    return std::round(valueAtDensity(points, density) * 2) / 2;
}

void writeLevelFiles(const std::filesystem::path& folder, const LevelInfo& info, const std::vector<DifficultyChart>& charts,
                     const std::vector<LightEvent>& lights) {
    writeLevelFiles(
        folder, info, charts,
        lightsJson(GroupLights{.events = lights, .colors = {}, .turns = {}, .moves = {}}, info.beatsPerMinute / 60, info.framesPerSecond));
}

void writeLevelFiles(const std::filesystem::path& folder, const LevelInfo& info, const std::vector<DifficultyChart>& charts,
                     const GroupLights& lights) {
    writeLevelFiles(folder, info, charts, lightsJson(lights, info.beatsPerMinute / 60, info.framesPerSecond));
}

std::string sanitizedFileName(const std::string& name, std::size_t maxBytes) {
    constexpr std::string_view forbidden = "/\\:*?\"<>|";
    std::string cleaned;
    for (char character : name) {
        const bool isControl = static_cast<unsigned char>(character) < 0x20;
        if (!isControl && forbidden.find(character) == std::string_view::npos) {
            cleaned.push_back(character);
        }
    }
    std::size_t length = std::min(cleaned.size(), maxBytes);
    while (length > 0 && length < cleaned.size() && isContinuationByte(cleaned[length])) {
        length--;
    }
    cleaned.resize(length);
    if (cleaned.empty()) {
        return "song";
    }
    return cleaned;
}

std::filesystem::path publishLevel(const std::filesystem::path& temporaryFolder, const std::filesystem::path& levelsRoot,
                                   const std::string& baseName) {
    std::filesystem::create_directories(levelsRoot);
    std::filesystem::path destination = levelsRoot / utf8Path(baseName);
    for (int copy = 2; std::filesystem::exists(destination); copy++) {
        destination = levelsRoot / utf8Path(baseName + " (" + std::to_string(copy) + ")");
    }
    std::filesystem::rename(temporaryFolder, destination);
    return destination;
}

}
