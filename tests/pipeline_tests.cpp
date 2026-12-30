// End-to-end runs with the real model files; run from the project root.
#include "testing.hpp"

#include "autochart/density.hpp"
#include "autochart/generation.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/parallel.hpp"
#include "autochart/vorbis_reader.hpp"
#include "autochart/vorbis_writer.hpp"
#include "ffmpeg_decoder.hpp"
#include "inspection.hpp"
#include "model/charter.hpp"

#include <nlohmann/json.hpp>

#include <cmath>
#include <format>
#include <fstream>
#include <numbers>
#include <numeric>
#include <random>

using namespace autochart;

namespace {

const std::filesystem::path workDirectory = "build/test-work";

// Clicks on a 0.5 s grid over a quiet tone: something with obvious onsets.
StereoAudio clickTrack(double seconds, int sampleRate) {
    StereoAudio audio{.sampleRate = sampleRate, .channelCount = 2, .left = {}, .right = {}};
    std::mt19937 random(7);
    std::uniform_real_distribution<float> noise(-0.8f, 0.8f);
    for (int index = 0; index < static_cast<int>(seconds * sampleRate); index++) {
        float sample = 0.05f * static_cast<float>(std::sin(2 * std::numbers::pi * 220 * index / sampleRate));
        const int sinceClick = index % (sampleRate / 2);
        if (sinceClick < sampleRate / 50) {
            sample += noise(random) * (1 - sinceClick / (sampleRate / 50.0f));
        }
        audio.left.push_back(sample);
        audio.right.push_back(sample);
    }
    return audio;
}

class FixedAudioDecoder : public AudioDecoder {
public:
    explicit FixedAudioDecoder(StereoAudio audio) : audio(std::move(audio)) {}

    StereoAudio decode(const std::filesystem::path&, const CancellationToken&) override {
        return audio;
    }

private:
    StereoAudio audio;
};

std::filesystem::path placeholderSong() {
    std::filesystem::create_directories(workDirectory);
    const std::filesystem::path path = workDirectory / "Some Artist - Click \"Track\".mp3";
    std::ofstream(path) << "decoded by the test double";
    return path;
}

nlohmann::json readJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

void ignoreProgress(const std::string&, double) {}

}

TEST(vorbisFilesAreRecognisedAndStaySampleAligned) {
    std::filesystem::create_directories(workDirectory);
    const std::filesystem::path path = workDirectory / "click.egg";
    const StereoAudio original = clickTrack(10, 44100);
    writeVorbisFile(original, path, CancellationToken());
    CHECK(isOggVorbisFile(path));
    CHECK(!isOggVorbisFile("models/beat-saber/manifest.json"));

    const StereoAudio decoded = FfmpegDecoder().decode(path, CancellationToken());
    CHECK(decoded.sampleRate == 44100);
    CHECK(decoded.left.size() == original.left.size());
    double difference = 0;
    double energy = 0;
    for (std::size_t index = 0; index < original.left.size(); index++) {
        difference += std::pow(decoded.left[index] - original.left[index], 2);
        energy += std::pow(original.left[index], 2);
    }
    CHECK(difference / energy < 0.1);
}

TEST(theVorbisReaderMatchesFfmpeg) {
    std::filesystem::create_directories(workDirectory);
    const std::filesystem::path path = workDirectory / "sides.egg";
    StereoAudio original = clickTrack(10, 44100);
    for (float& sample : original.right) {
        sample *= 0.3f;
    }
    writeVorbisFile(original, path, CancellationToken());
    const StereoAudio expected = FfmpegDecoder().decode(path, CancellationToken());
    const StereoAudio actual = readVorbisFile(path, CancellationToken());

    CHECK(actual.sampleRate == 44100 && actual.channelCount == 2);
    CHECK(actual.left.size() == expected.left.size() && actual.right.size() == expected.right.size());
    float largestDifference = 0;
    for (std::size_t index = 0; index < expected.left.size(); index++) {
        largestDifference = std::max(largestDifference, std::abs(actual.left[index] - expected.left[index]));
        largestDifference = std::max(largestDifference, std::abs(actual.right[index] - expected.right[index]));
    }
    CHECK(largestDifference < 1e-3f);
    CHECK_THROWS(readVorbisFile("models/beat-saber/manifest.json", CancellationToken()), UserError);
}

TEST(previewsStartAfterAThirdOfTheSong) {
    std::filesystem::create_directories(workDirectory);
    const std::filesystem::path path = workDirectory / "preview.egg";
    writeVorbisFile(clickTrack(30, 44100), path, CancellationToken());
    const StereoAudio song = readVorbisFile(path, CancellationToken());
    const StereoAudio preview = readVorbisPreview(path, 5, CancellationToken());
    CHECK(std::abs(preview.durationSeconds() - 5) < 0.1);
    CHECK(std::equal(preview.left.begin(), preview.left.end(), song.left.begin() + song.left.size() / 3));

    CHECK(previewStart(30, 25) == 5);
    CHECK(previewStart(10, 20) == 0);
    CHECK(std::abs(readVorbisPreview(path, 60, CancellationToken()).durationSeconds() - 30) < 0.1);
    CHECK(interleaved({.sampleRate = 1, .left = {1, 2}, .right = {3, 4}}) == std::vector<float>({1, 3, 2, 4}));
}

TEST(parallelWorkRunsEveryTaskOnceAndReportsFailures) {
    std::vector<int> runs(20, 0);
    runInParallel(runs.size(), 4, [&](std::size_t index) { runs[index]++; });
    CHECK(runs == std::vector<int>(20, 1));
    CHECK_THROWS(runInParallel(5, 3,
                               [](std::size_t index) {
                                   if (index == 2) {
                                       throw UserError("third");
                                   }
                               }),
                 UserError);
}

TEST(aLevelHoldsEveryRequestedDifficulty) {
    std::filesystem::remove_all(workDirectory / "all");
    FixedAudioDecoder decoder(clickTrack(40, 44100));
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 1, 3});
    double lastProgress = 0;
    const GenerationResult result = generateLevel(
        {placeholderSong(), {{allDifficulties.begin(), allDifficulties.end()}, {}}, workDirectory / "all", "assets/cover.png"}, decoder,
        *model, FixedTempoFitter(), CancellationToken(), [&](const std::string&, double fraction) {
            CHECK(fraction >= lastProgress && fraction <= 1);
            lastProgress = fraction;
        });

    const nlohmann::json beatmaps = readJson(workDirectory / "all" / "Info.dat")["_difficultyBeatmapSets"][0]["_difficultyBeatmaps"];
    CHECK(beatmaps.size() == 5);
    std::size_t noteCount = 0;
    for (const nlohmann::json& beatmap : beatmaps) {
        const std::string name = beatmap["_difficulty"];
        CHECK(beatmap["_beatmapFilename"] == name + "Standard.dat");
        noteCount += readJson(workDirectory / "all" / (name + "Standard.dat"))["colorNotes"].size();
    }
    CHECK(noteCount == result.noteCount);
}

TEST(generatingASongWritesAPublishableLevel) {
    for (const char* output : {"temporary", "levels", "other"}) {
        std::filesystem::remove_all(workDirectory / output);
    }
    FixedAudioDecoder decoder(clickTrack(40, 44100));
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
    double lastProgress = 0;
    const GenerationResult result =
        generateLevel({placeholderSong(), {{Difficulty::Hard}, {}, 31}, workDirectory / "temporary", "assets/cover.png"}, decoder, *model,
                      FixedTempoFitter(), CancellationToken(), [&](const std::string&, double fraction) {
                          CHECK(fraction >= lastProgress && fraction <= 1);
                          lastProgress = fraction;
                      });
    CHECK(result.noteCount > 20);
    CHECK(result.songName == "Click \"Track\"");

    const std::filesystem::path level = publishLevel(workDirectory / "temporary", workDirectory / "levels", "AutoChart test");
    const nlohmann::json info = readJson(level / "Info.dat");
    CHECK(info["_songAuthorName"] == "Some Artist");
    CHECK(info["_customData"]["_autoChartSeed"] == 31);
    CHECK(info["_difficultyBeatmapSets"][0]["_difficultyBeatmaps"][0]["_beatmapFilename"] == "HardStandard.dat");
    CHECK(info["_songFilename"] == "song.egg" && isOggVorbisFile(level / "song.egg"));
    CHECK(std::filesystem::exists(level / "cover.png"));
    CHECK(readJson(level / "HardStandard.dat")["colorNotes"].size() == result.noteCount);
    CHECK(publishLevel(workDirectory / "levels" / "AutoChart test", workDirectory / "other", "x").filename() == "x");
}

TEST(generatedChartsKeepTheirDifficultysRules) {
    const Manifest manifest = readManifest("models/beat-saber/manifest.json");
    const CancellationToken cancellation;
    GenerationContext context{cancellation, ignoreProgress, {}};
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
    const ModelChart chart = model->generate(clickTrack(40, 44100), {{Difficulty::Normal}, {}}, context).charts.front();
    const DifficultySpec& spec = manifest.difficulties[static_cast<std::size_t>(Difficulty::Normal)];

    CHECK(chart.beatProbabilities.size() == 4001 && chart.onsetProbabilities.size() == 4001);
    CHECK(chart.instants.size() > 20 && chart.instants.front().frame >= manifest.leadInFrames);
    PlayabilityMask mask(spec.playability);
    int previousFrame = -manifest.windows.windowFrames;
    for (const Instant& instant : chart.instants) {
        CHECK(instant.left || instant.right);
        CHECK(instant.frame - previousFrame >= spec.minSpacingFrames);
        previousFrame = instant.frame;
        const double seconds = instant.frame / 100.0;
        CHECK(!instant.left || mask.isReady(Hand::Left, seconds));
        CHECK(!instant.right || mask.isReady(Hand::Right, seconds));
        if (instant.left) {
            CHECK(instant.left->direction == Any || mask.allows(Hand::Left, *instant.left, seconds, std::nullopt));
            mask.record(Hand::Left, *instant.left, seconds);
        }
        if (instant.right) {
            CHECK(instant.right->direction == Any || mask.allows(Hand::Right, *instant.right, seconds, instant.left));
            mask.record(Hand::Right, *instant.right, seconds);
        }
    }
}

TEST(aDensityDecidesHowManyNotesComeAndIsWrittenDown) {
    const CancellationToken cancellation;
    GenerationContext context{cancellation, ignoreProgress, {}};
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
    const StereoAudio audio = clickTrack(20, 44100);
    const auto countAt = [&](std::optional<double> density) {
        ChartRequest request{.difficulties = {Difficulty::Hard}, .extras = {}, .seed = 7};
        request.densities = sameDensity(request.difficulties, density);
        return model->generate(audio, request, context).charts.front().instants.size();
    };
    CHECK(countAt(1) < countAt(std::nullopt) && countAt(std::nullopt) == countAt(2.82));

    const ChartRequest mixed{
        .difficulties = {Difficulty::Easy, Difficulty::Hard}, .extras = {}, .seed = 7, .densities = {{Difficulty::Easy, 5}}};
    const std::vector<ModelChart> charts = model->generate(audio, mixed, context).charts;
    CHECK(charts[0].instants.size() > charts[1].instants.size() && charts[1].instants.size() == countAt(std::nullopt));

    const std::filesystem::path folder = workDirectory / "density-level";
    std::filesystem::create_directories(folder);
    DifficultyChart dense{.difficulty = Difficulty::ExpertPlus, .instants = {}, .instantBeats = {}, .extras = {}, .instantsPerSecond = 8};
    DifficultyChart usual{.difficulty = Difficulty::Hard, .instants = {}, .instantBeats = {}, .extras = {}, .instantsPerSecond = 2.8};
    writeLevelFiles(folder, {}, {usual, dense}, std::vector<LightEvent>{});
    const nlohmann::json written = readJson(folder / "Info.dat")["_difficultyBeatmapSets"][0]["_difficultyBeatmaps"];
    CHECK(written[0]["_customData"] == nlohmann::json({{"_autoChartDensity", 2.8}}));
    CHECK(written[1]["_customData"]["_difficultyLabel"] == "8.0/s" && written[1]["_customData"]["_autoChartDensity"] == 8);
    CHECK(written[1]["_noteJumpMovementSpeed"] == 19);
}

TEST(switchedOffExtrasAreLeftOut) {
    const CancellationToken cancellation;
    GenerationContext context{cancellation, ignoreProgress, {}};
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
    const StereoAudio audio = clickTrack(40, 44100);
    // Charts are drawn at random, and one of so short a song may come with few lights or without any extras.
    constexpr int maxCharts = 10;
    bool hasEverything = false;
    for (int chart = 0; chart < maxCharts && !hasEverything; chart++) {
        const SongCharts everything = model->generate(audio, {{Difficulty::ExpertPlus}, {}, static_cast<unsigned>(chart)}, context);
        const ChartExtras& extras = everything.charts.front().extras;
        const std::size_t extraCount = extras.arcs.size() + extras.chains.size() + extras.bombs.size() + extras.walls.size();
        hasEverything = everything.lightShow.size() > 40 && extraCount > 0;
    }
    CHECK(hasEverything);

    const SongCharts without = model->generate(audio, {{Difficulty::ExpertPlus}, switchesWithout("arcs bombs walls lights")}, context);
    const ChartExtras& left = without.charts.front().extras;
    CHECK(without.lightShow.empty() && left.arcs.empty() && left.bombs.empty() && left.walls.empty());
}

// Every note as text.
std::vector<std::string> notesOf(const SongCharts& song) {
    std::vector<std::string> notes;
    for (const Instant& instant : song.charts.front().instants) {
        for (const std::optional<Note>& note : {instant.left, instant.right}) {
            const Note shown = note.value_or(Note{-1, -1, -1});
            notes.push_back(std::format("{} {} {} {}", instant.frame, shown.column, shown.row, shown.direction));
        }
    }
    return notes;
}

TEST(aSeedKeepsTheNotesWhenOtherThingsChange) {
    const CancellationToken cancellation;
    GenerationContext context{cancellation, ignoreProgress, {}};
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
    const StereoAudio audio = clickTrack(20, 44100);
    const auto notesWith = [&](const char* without, unsigned seed) {
        return notesOf(model->generate(audio, {{Difficulty::Expert}, switchesWithout(without), seed}, context));
    };
    const std::vector<std::string> notes = notesWith("", 7);
    CHECK(!notes.empty() && notesWith("", 7) == notes);
    CHECK(notesWith("lights", 7) == notes && notesWith("bombs walls", 7) == notes);
    CHECK(notesWith("", 1000) != notes);
}

TEST(aContinuationOnlyWritesItsSpan) {
    const CancellationToken cancellation;
    GenerationContext context{cancellation, ignoreProgress, {}};
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
    const Manifest manifest = readManifest("models/beat-saber/manifest.json");
    const DifficultySpec& spec = manifest.difficulties[static_cast<std::size_t>(Difficulty::Expert)];
    const StereoAudio audio = clickTrack(40, 44100);
    const std::vector<Instant> before = model->generate(audio, {{Difficulty::Expert}, {}, 7, {}}, context).charts.front().instants;

    // Both ends lie inside a window.
    constexpr int firstFrame = 1100;
    constexpr int endFrame = 2700;
    const auto isInside = [](const Instant& instant) { return instant.frame >= firstFrame && instant.frame < endFrame; };
    std::vector<Instant> given = before;
    std::erase_if(given, isInside);
    ChartRequest request{{Difficulty::Expert}, {}, 1000, {}, Continuation{given, firstFrame, endFrame, given, {}}};
    std::vector<Instant> after = model->generate(audio, request, context).charts.front().instants;

    const auto writtenCount = std::ranges::count_if(after, isInside);
    CHECK(writtenCount > 10 && after != before);
    PlayabilityMask mask(spec.playability);
    for (const Instant& instant : after) {
        const double seconds = instant.frame / 100.0;
        CHECK(!instant.left || instant.left->direction == Any || mask.allows(Hand::Left, *instant.left, seconds, std::nullopt));
        CHECK(!instant.right || instant.right->direction == Any || mask.allows(Hand::Right, *instant.right, seconds, std::nullopt));
        if (instant.left) {
            mask.record(Hand::Left, *instant.left, seconds);
        }
        if (instant.right) {
            mask.record(Hand::Right, *instant.right, seconds);
        }
    }
    std::erase_if(after, isInside);
    CHECK(after == given);
}

TEST(theManifestsSlotsAreThoseTheWriterReads) {
    const Manifest manifest = readManifest("models/beat-saber/manifest.json");
    for (const EventSpec& spec : {manifest.lights, manifest.extras}) {
        const std::size_t choices = std::accumulate(spec.slotChoices.begin(), spec.slotChoices.end(), std::size_t{0});
        CHECK(spec.interactions.size() == choices * choices);
    }
    CHECK(manifest.lights.slotChoices.size() == 9 && manifest.extras.slotChoices.size() == 18);
    CHECK(manifest.lights.slotChoices.back() == 1 + static_cast<int>(manifest.events.laserSpeeds.size()));
    CHECK(manifest.extras.slotChoices.back() == 1 + 3 * static_cast<int>(manifest.events.wallSeconds.size()));
}

TEST(inspectionWritesChartsAndWhatTheyAreBasedOn) {
    const std::filesystem::path folder = workDirectory / "inspection";
    std::filesystem::remove_all(folder);
    const std::vector<Color> greenCover(100, Color{0.1, 0.8, 0.2});
    inspectSong(clickTrack(12, 44100), greenCover, {"models/beat-saber", true, 1, 5}, folder, CancellationToken(), ignoreProgress);

    const nlohmann::json song = readJson(folder / "inspection.json");
    CHECK(song["durationSeconds"] == 12 && !song["modelVersion"].get<std::string>().empty());
    CHECK(std::filesystem::file_size(folder / "spectrogram.bin") == 1201 * 80);
    CHECK(stageNamed(song["stage"].get<std::string>()) && song["stageColors"]["second"][1] == 1);
    CHECK(song["parts"].back()["endSeconds"] == 12.01);
    CHECK(!song["lightShows"]["Normal"].empty() && !song["groupShows"]["Normal"].empty());
    for (Difficulty difficulty : allDifficulties) {
        const nlohmann::json chart = readJson(folder / (std::string(difficultyName(difficulty)) + ".json"));
        CHECK(chart["onsetProbabilities"].size() == 1201 && chart["beatProbabilities"].size() == 1201);
        CHECK(chart["noteJumpSpeed"] == noteJumpSpeed(difficulty));
        CHECK(!chart["instants"].empty());
        CHECK(chart["extras"].size() == 4 && !chart["lights"].empty());
    }
}

TEST(decodingInStepsGivesTheScoresOfOnePass) {
    const Manifest manifest = readManifest("models/beat-saber/manifest.json");
    // The int8 weights round each pass on its own.
    OnnxGraphs graphs("models/beat-saber", false, 1);
    const SongFeatures silence{.values = {},
                               .frameCount = 0,
                               .melBands = manifest.audio.melBands,
                               .balanceBands = manifest.audio.balanceBands,
                               .silentMel = manifest.audio.silentMel};
    std::vector<float> input = silence.span(0, manifest.windows.windowFrames + 2 * manifest.windows.marginFrames);
    EncodedWindow window = graphs.encode(input, silence.bands(), 3);

    const std::vector<int> tokens{manifest.tokens.bos, manifest.tokens.difficultyBase, manifest.tokens.sep, manifest.tokens.timeBase + 40,
                                  manifest.tokens.leftNone + 5};
    DecoderCache whole;
    DecoderCache stepped;
    const std::vector<float> expected = graphs.decode(window, whole, tokens);
    graphs.decode(window, stepped, std::span(tokens).first(2));
    graphs.decode(window, stepped, std::span(tokens).subspan(2, 2));
    const std::vector<float> actual = graphs.decode(window, stepped, std::span(tokens).last(1));
    CHECK(expected.size() == 218 && actual.size() == 218);
    for (std::size_t index = 0; index < expected.size(); index++) {
        CHECK(std::abs(expected[index] - actual[index]) < 1e-3);
    }
}

TEST(takenLevelNamesGetASuffix) {
    std::filesystem::remove_all(workDirectory / "names");
    std::filesystem::create_directories(workDirectory / "names" / "levels" / "a");
    std::filesystem::create_directories(workDirectory / "names" / "temporary");
    CHECK(publishLevel(workDirectory / "names" / "temporary", workDirectory / "names" / "levels", "a").filename() == "a (2)");
}

TEST(cancellingDuringGenerationStopsIt) {
    FixedAudioDecoder decoder(clickTrack(30, 44100));
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 2});
    CancellationToken cancellation;
    CHECK_THROWS(generateLevel({placeholderSong(), {{Difficulty::Easy}, {}}, workDirectory / "cancelled", "assets/cover.png"}, decoder,
                               *model, FixedTempoFitter(), cancellation,
                               [&](const std::string& stage, double) {
                                   if (stage == "Writing notes") {
                                       cancellation.cancel();
                                   }
                               }),
                 GenerationCancelled);
}

TEST(badInputGivesPlainErrors) {
    FixedAudioDecoder decoder(clickTrack(2, 44100));
    const std::unique_ptr<ChartModel> model = loadChartModel({"models/beat-saber", true, 1});
    CHECK_THROWS(generateLevel({placeholderSong(), {{Difficulty::Easy}, {}}, workDirectory / "short", "assets/cover.png"}, decoder, *model,
                               FixedTempoFitter(), CancellationToken(), ignoreProgress),
                 UserError);
    CHECK_THROWS(loadChartModel({"build/nowhere", true, 1}), UserError);
    CHECK_THROWS(FfmpegDecoder().decode("models/beat-saber/manifest.json", CancellationToken()), UserError);
}
