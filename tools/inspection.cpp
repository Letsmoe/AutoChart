#include "inspection.hpp"

#include "autochart/beat_tracker.hpp"
#include "autochart/chart_seed.hpp"
#include "autochart/dragons_show.hpp"
#include "autochart/errors.hpp"
#include "autochart/extra_rules.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/light_show.hpp"
#include "autochart/lights_json.hpp"
#include "autochart/stage.hpp"
#include "model/song_charter.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>

namespace autochart {
namespace {

using Json = nlohmann::ordered_json;

// The spectrogram's darkest and brightest levels, as shares of the song's values below them.
constexpr double quietestShare = 0.05;
constexpr double loudestShare = 0.997;

void writeFile(const std::filesystem::path& path, const std::string& content) {
    std::ofstream file(path, std::ios::binary);
    file << content;
    file.close();
    if (!file) {
        throw UserError("Could not write " + path.string());
    }
}

std::vector<float> melValues(const SongFeatures& features) {
    std::vector<float> mel;
    mel.reserve(static_cast<std::size_t>(features.frameCount) * features.melBands);
    for (int frame = 0; frame < features.frameCount; frame++) {
        const auto first = features.values.begin() + static_cast<std::size_t>(frame) * features.bands();
        mel.insert(mel.end(), first, first + features.melBands);
    }
    return mel;
}

float valueAtShare(std::vector<float> values, double share) {
    const auto position = values.begin() + static_cast<std::ptrdiff_t>(share * (values.size() - 1));
    std::nth_element(values.begin(), position, values.end());
    return *position;
}

std::string spectrogramBytes(const SongFeatures& features) {
    const std::vector<float> mel = melValues(features);
    const float quietest = valueAtShare(mel, quietestShare);
    const float range = std::max(valueAtShare(mel, loudestShare) - quietest, 1e-6f);
    std::string bytes;
    bytes.reserve(mel.size());
    for (float value : mel) {
        bytes.push_back(static_cast<char>(std::lround(std::clamp((value - quietest) / range, 0.0f, 1.0f) * 255)));
    }
    return bytes;
}

Json noteJson(const std::optional<Note>& note) {
    if (!note) {
        return nullptr;
    }
    return Json{{"column", note->column}, {"row", note->row}, {"direction", note->direction}};
}

Json roundedJson(const std::vector<float>& probabilities) {
    Json rounded = Json::array();
    for (float probability : probabilities) {
        rounded.push_back(std::round(probability * 1000.0) / 1000.0);
    }
    return rounded;
}

const char* handName(Hand hand) {
    if (hand == Hand::Left) {
        return "left";
    }
    return "right";
}

const Note& noteAt(const Instant& instant, Hand hand) {
    if (hand == Hand::Left) {
        return *instant.left;
    }
    return *instant.right;
}

Json extrasJson(const ModelChart& chart) {
    const auto secondsOf = [&](int frame) { return static_cast<double>(frame) / chart.framesPerSecond; };
    Json arcs = Json::array();
    for (const Arc& arc : chart.extras.arcs) {
        const Instant& head = chart.instants[arc.head];
        const Instant& tail = chart.instants[arc.tail];
        arcs.push_back(Json{{"hand", handName(arc.hand)},
                            {"seconds", secondsOf(head.frame)},
                            {"endSeconds", secondsOf(tail.frame)},
                            {"head", noteJson(noteAt(head, arc.hand))},
                            {"tail", noteJson(noteAt(tail, arc.hand))}});
    }
    Json chains = Json::array();
    for (const Chain& chain : chart.extras.chains) {
        const Instant& instant = chart.instants[chain.instant];
        const Note& head = noteAt(instant, chain.hand);
        chains.push_back(Json{{"hand", handName(chain.hand)},
                              {"seconds", secondsOf(instant.frame)},
                              {"head", noteJson(head)},
                              {"tail", noteJson(chainTail(head, chain.cells))}});
    }
    Json bombs = Json::array();
    for (const Bomb& bomb : chart.extras.bombs) {
        bombs.push_back(Json{{"seconds", secondsOf(bomb.frame)}, {"column", bomb.column}, {"row", bomb.row}});
    }
    Json walls = Json::array();
    for (const Wall& wall : chart.extras.walls) {
        walls.push_back(Json{{"seconds", secondsOf(wall.frame)},
                             {"endSeconds", secondsOf(wall.frame) + wall.seconds},
                             {"column", wall.column},
                             {"row", wall.row},
                             {"width", wall.width},
                             {"height", wall.height}});
    }
    return Json{{"arcs", arcs}, {"chains", chains}, {"bombs", bombs}, {"walls", walls}};
}

Json lightsJson(const std::vector<LightEvent>& lights, int framesPerSecond) {
    Json events = Json::array();
    for (const LightEvent& light : lights) {
        events.push_back(Json{{"seconds", static_cast<double>(light.frame) / framesPerSecond},
                              {"type", light.type},
                              {"value", light.value},
                              {"brightness", light.brightness}});
    }
    return events;
}

Json partsJson(const SongPlan& plan, int framesPerSecond) {
    Json parts = Json::array();
    for (const SongPart& part : plan.parts) {
        parts.push_back(Json{{"seconds", static_cast<double>(part.firstFrame) / framesPerSecond},
                             {"endSeconds", static_cast<double>(part.endFrame) / framesPerSecond},
                             {"kind", partKindName(part.kind)},
                             {"startsWithDrop", part.startsWithDrop},
                             {"look", part.look}});
    }
    return parts;
}

// The show for the stage with group lights, in the entries of a level file at one beat a second.
Json groupShowJson(const SongCharts& song, int framesPerSecond) {
    const std::vector<int> beats = trackBeats(song.charts.front().beatProbabilities, framesPerSecond);
    return lightsJson(dragonsShow(song.plan, beats, framesPerSecond), 1, framesPerSecond);
}

Json colorJson(const Color& color) {
    return Json::array({color.red, color.green, color.blue});
}

Json stageColorsJson(const StageColors& colors) {
    return Json{{"first", colorJson(colors.first)},
                {"second", colorJson(colors.second)},
                {"firstAtPeaks", colorJson(colors.firstAtPeaks)},
                {"secondAtPeaks", colorJson(colors.secondAtPeaks)},
                {"left", colorJson(colors.hands.left)},
                {"right", colorJson(colors.hands.right)}};
}

Json chartJson(const ModelChart& chart, Difficulty difficulty, const Json& lights) {
    Json instants = Json::array();
    for (const Instant& instant : chart.instants) {
        instants.push_back(Json{
            {"seconds", static_cast<double>(instant.frame) / chart.framesPerSecond},
            {"left", noteJson(instant.left)},
            {"right", noteJson(instant.right)},
        });
    }
    return Json{
        {"noteJumpSpeed", noteJumpSpeed(difficulty)},
        {"instants", instants},
        {"extras", extrasJson(chart)},
        {"lights", lights},
        {"onsetProbabilities", roundedJson(chart.onsetProbabilities)},
        {"beatProbabilities", roundedJson(chart.beatProbabilities)},
    };
}

}

void inspectSong(const StereoAudio& audio, const std::vector<Color>& coverPixels, const ModelOptions& options,
                 const std::filesystem::path& folder, const CancellationToken& cancellation, const ProgressCallback& reportProgress) {
    LoadedModel model(options);
    const Manifest& manifest = model.manifest;
    GenerationContext context{cancellation, reportProgress, {}};
    const SongFeatures features = computeFeatures(trainingAudio(audio, manifest.audio.sampleRate, cancellation), manifest.audio,
                                                  model.notes, model.options.threadCount, context);
    std::filesystem::create_directories(folder);
    writeFile(folder / "spectrogram.bin", spectrogramBytes(features));

    const ChartRequest request{.difficulties = {allDifficulties.begin(), allDifficulties.end()}, .extras = {}, .seed = randomSeed()};
    const SongCharts song = chartAll(features, request, model, context);
    const Json lights = lightsJson(song.lightShow, manifest.audio.framesPerSecond);
    for (std::size_t index = 0; index < song.charts.size(); index++) {
        const Difficulty difficulty = allDifficulties[index];
        writeFile(folder / (std::string(difficultyName(difficulty)) + ".json"), chartJson(song.charts[index], difficulty, lights).dump());
    }
    writeFile(folder / "inspection.json",
              Json{
                  {"durationSeconds", audio.durationSeconds()},
                  {"modelVersion", manifest.modelVersion},
                  {"framesPerSecond", manifest.audio.framesPerSecond},
                  {"melBands", manifest.audio.melBands},
                  {"confidentFrom", manifest.onsetPeaks.threshold},
                  {"fillerFrom", manifest.onsetPeaks.floor},
                  {"stage", stageName(fittingStage(song.plan.character))},
                  {"stageColors", stageColorsJson(colorsOfPicture(coverPixels).value_or(StageColors{}))},
                  {"parts", partsJson(song.plan, manifest.audio.framesPerSecond)},
                  {"groupShows", {{"Normal", groupShowJson(song, manifest.audio.framesPerSecond)}}},
                  {"lightShows", {{"Normal", lights}}},
              }
                  .dump());
}

}
