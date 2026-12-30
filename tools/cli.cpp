// Runs the headset's generation code on a PC.
#include "autochart/chart_seed.hpp"
#include "autochart/density.hpp"
#include "autochart/generation.hpp"
#include "autochart/level_writer.hpp"
#include "autochart/tokens.hpp"
#include "autochart/vorbis_reader.hpp"
#include "autochart/vorbis_writer.hpp"
#include "cover_picture.hpp"
#include "ffmpeg_decoder.hpp"
#include "inspection.hpp"
#include "model/charter.hpp"
#include "sync_command.hpp"

#include <fstream>
#include <iostream>
#include <map>

using namespace autochart;

namespace {

struct Arguments {
    std::string command;
    std::map<std::string, std::string> options;

    std::string get(const std::string& name, const std::string& fallback) const {
        const auto found = options.find(name);
        if (found == options.end()) {
            return fallback;
        }
        return found->second;
    }
};

Arguments parseArguments(int argumentCount, char** argumentValues) {
    Arguments arguments;
    if (argumentCount > 1) {
        arguments.command = argumentValues[1];
    }
    for (int index = 2; index + 1 < argumentCount; index += 2) {
        arguments.options[argumentValues[index]] = argumentValues[index + 1];
    }
    return arguments;
}

Difficulty difficultyNamed(const std::string& name) {
    for (Difficulty difficulty : allDifficulties) {
        if (difficultyName(difficulty) == name) {
            return difficulty;
        }
    }
    throw UserError("Unknown difficulty: " + name);
}

std::vector<float> readFloats(const std::string& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        throw UserError("Cannot read " + path);
    }
    std::vector<float> values(static_cast<std::size_t>(file.tellg()) / sizeof(float));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(values.data()), values.size() * sizeof(float));
    return values;
}

void writeFloats(const std::string& path, const std::vector<float>& values) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(values.data()), values.size() * sizeof(float));
}

void printProgress(const std::string& stage, double fraction) {
    std::cerr << "\r" << stage << " " << static_cast<int>(fraction * 100) << "%   " << std::flush;
}

ModelOptions modelOptions(const Arguments& arguments) {
    return ModelOptions{
        .directory = arguments.get("--models", "models/beat-saber"),
        .quantized = arguments.get("--weights", "int8") == "int8",
        .threadCount = std::stoi(arguments.get("--threads", "2")),
        .parallelDifficulties = std::stoi(arguments.get("--parallel", "1")),
    };
}

// "All", or the name of one difficulty.
std::vector<Difficulty> difficultiesNamed(const std::string& name) {
    if (name == "All") {
        return {allDifficulties.begin(), allDifficulties.end()};
    }
    return {difficultyNamed(name)};
}

// None leaves the choice to the song.
std::optional<Stage> chosenStage(const Arguments& arguments) {
    if (!arguments.options.contains("--stage")) {
        return std::nullopt;
    }
    const std::string name = arguments.get("--stage", "");
    const std::optional<Stage> stage = stageNamed(name);
    if (!stage) {
        throw UserError("Unknown stage: " + name);
    }
    return stage;
}

std::optional<double> chosenDensity(const Arguments& arguments) {
    if (!arguments.options.contains("--density")) {
        return std::nullopt;
    }
    return std::stod(arguments.get("--density", ""));
}

// Without a name, the one that is closest to the density.
std::string chosenDifficulty(const Arguments& arguments) {
    const std::optional<double> density = chosenDensity(arguments);
    if (density) {
        return arguments.get("--difficulty", std::string(difficultyName(nearestDifficulty(*density))));
    }
    return arguments.get("--difficulty", "Hard");
}

unsigned chosenSeed(const Arguments& arguments) {
    if (!arguments.options.contains("--seed")) {
        return randomSeed();
    }
    return static_cast<unsigned>(std::stoul(arguments.get("--seed", "")));
}

std::vector<Color> chosenCoverPixels(const Arguments& arguments) {
    if (arguments.options.contains("--cover")) {
        return picturePixels(arguments.get("--cover", ""));
    }
    return songCoverPixels(arguments.get("--song", ""));
}

// Reads Vorbis as the headset does and leaves other formats to ffmpeg.
class SongDecoder : public AudioDecoder {
public:
    StereoAudio decode(const std::filesystem::path& songPath, const CancellationToken& cancellation) override {
        if (isOggVorbisFile(songPath)) {
            return readVorbisFile(songPath, cancellation);
        }
        return FfmpegDecoder().decode(songPath, cancellation);
    }
};

void generate(const Arguments& arguments) {
    SongDecoder decoder;
    const std::unique_ptr<ChartModel> model = loadChartModel(modelOptions(arguments));
    const CancellationToken cancellation;
    const std::vector<Difficulty> difficulties = difficultiesNamed(chosenDifficulty(arguments));
    const GenerationResult result = generateLevel(
        {
            .songPath = arguments.get("--song", ""),
            .charts = {.difficulties = difficulties,
                       .extras = switchesWithout(arguments.get("--without", "")),
                       .seed = chosenSeed(arguments),
                       .amounts = {.arcs = std::stod(arguments.get("--arcs", "0")), .chains = std::stod(arguments.get("--chains", "0"))},
                       .densities = sameDensity(difficulties, chosenDensity(arguments))},
            .levelFolder = arguments.get("--out", "build/level"),
            .coverPath = arguments.get("--cover", "assets/cover.png"),
            .coverPixels = chosenCoverPixels(arguments),
            .stage = chosenStage(arguments),
        },
        decoder, *model, FixedTempoFitter(), cancellation, printProgress);
    std::cerr << "\n";
    std::cout << result.noteCount << " notes on " << stageName(result.stage) << ", " << result.songDurationSeconds << " s song, "
              << result.timings.totalSeconds << " s total (decode " << result.timings.decodeSeconds << ", mel "
              << result.timings.model.melSeconds << ", encoder " << result.timings.model.encoderSeconds << ", decoder "
              << result.timings.model.decoderSeconds << ", extras " << result.timings.model.extrasSeconds << ", lights "
              << result.timings.model.lightsSeconds << ", write " << result.timings.writeSeconds << "; song file "
              << result.timings.audioEncodeSeconds << " alongside)\n";
}

// --stereo24k takes the training audio (all left samples, then all right ones); --song goes through this
// code's own decoder and resampler.
StereoAudio dumpAudio(const Arguments& arguments, int sampleRate) {
    if (!arguments.options.contains("--stereo24k")) {
        const CancellationToken cancellation;
        return trainingAudio(SongDecoder().decode(arguments.get("--song", ""), cancellation), sampleRate, cancellation);
    }
    const std::vector<float> samples = readFloats(arguments.get("--stereo24k", ""));
    const auto middle = samples.begin() + samples.size() / 2;
    return StereoAudio{.sampleRate = sampleRate, .channelCount = 2, .left = {samples.begin(), middle}, .right = {middle, samples.end()}};
}

// 0 for a resting hand, else 1 + the note's index.
int noteNumber(const std::optional<Note>& note) {
    if (!note) {
        return 0;
    }
    return 1 + noteIndex(*note);
}

// Prints every instant as frame, left and right, and writes the features the model saw, for comparison with
// the Python pipeline.
void dump(const Arguments& arguments) {
    const ModelOptions options = modelOptions(arguments);
    const Manifest manifest = readManifest(options.directory / "manifest.json");
    OnnxGraphs graphs(options.directory, options.quantized, options.threadCount);
    const CancellationToken cancellation;
    GenerationContext context{cancellation, [](const std::string&, double) {}, {}};

    const SongFeatures features = computeFeatures(dumpAudio(arguments, manifest.audio.sampleRate), manifest.audio, graphs, 1, context);
    writeFloats(arguments.get("--features", "build/features.f32"), features.values);

    const DifficultySpec spec = chartSpec(manifest, difficultyNamed(chosenDifficulty(arguments)), chosenDensity(arguments));
    for (const Instant& instant : chartSong(features, spec, manifest, graphs, context, 1).chart.instants) {
        std::cout << instant.frame << " " << noteNumber(instant.left) << " " << noteNumber(instant.right) << "\n";
    }
}

// Writes every difficulty's chart with what the model heard, for tools that show charts.
void inspect(const Arguments& arguments) {
    ModelOptions options = modelOptions(arguments);
    options.parallelDifficulties = static_cast<int>(allDifficulties.size());
    const CancellationToken cancellation;
    const StereoAudio audio = SongDecoder().decode(arguments.get("--song", ""), cancellation);
    inspectSong(audio, chosenCoverPixels(arguments), options, arguments.get("--out", "build/inspection"), cancellation, printProgress);
}

}

void sync(const Arguments& arguments) {
    const SyncSettings settings{.isDownloading = arguments.get("--download", "yes") == "yes",
                                .isUploading = arguments.get("--upload", "no") == "yes"};
    syncFolder(arguments.get("--site", "http://127.0.0.1:3000"), arguments.get("--headset", "build/headset"), settings);
}

int main(int argumentCount, char** argumentValues) {
    const Arguments arguments = parseArguments(argumentCount, argumentValues);
    const std::map<std::string, void (*)(const Arguments&)> commands{
        {"generate", generate}, {"dump", dump}, {"inspect", inspect}, {"sync", sync}};
    const auto command = commands.find(arguments.command);
    if (command == commands.end()) {
        std::cerr << "usage: autochart_cli sync [--site <address>] [--headset <folder>] [--upload yes] [--download no]\n"
                     "usage: autochart_cli generate|dump|inspect --song <file> [--difficulty Hard] [--density 1..11] [--models dir] "
                     "[--weights int8|float] [--threads 2] [--without \"bombs walls\"] [--arcs -1..1] [--chains -1..1] [--seed <number>] "
                     "[--stage \"Big Mirror\"] [--cover picture] [--out path]\n";
        return 2;
    }
    try {
        command->second(arguments);
    } catch (const std::exception& failure) {
        std::cerr << "\nerror: " << failure.what() << "\n";
        return 1;
    }
    return 0;
}
