#include "model/song_charter.hpp"

#include "autochart/beat_tracker.hpp"
#include "autochart/parallel.hpp"
#include "model/charter.hpp"
#include "model/event_writer.hpp"
#include "model/stopwatch.hpp"

#include <algorithm>
#include <mutex>

namespace autochart {
namespace {

constexpr double chartingStart = 0.2;
constexpr double chartingEnd = 0.93;

// Joins the progress of difficulties that are charted at the same time.
class CombinedProgress {
public:
    CombinedProgress(std::size_t partCount, const ProgressCallback& report) : fractions(partCount, 0.0), report(report) {}

    ProgressCallback callback(std::size_t part) {
        return [this, part](const std::string& stage, double fraction) {
            const std::lock_guard lock(mutex);
            sum += fraction - fractions[part];
            fractions[part] = fraction;
            report(stage, chartingStart + (chartingEnd - chartingStart) * sum / fractions.size());
        };
    }

private:
    std::mutex mutex;
    std::vector<double> fractions;
    double sum = 0;
    const ProgressCallback& report;
};

// Notes, extras and lights draw from their own numbers, so that a change of one leaves the others alone.
enum class Drawing { Notes, Extras, Lights };

unsigned seedFor(const ChartRequest& request, Difficulty difficulty, Drawing drawing) {
    constexpr unsigned drawingCount = 3;
    return request.seed + drawingCount * static_cast<unsigned>(difficulty) + static_cast<unsigned>(drawing);
}

struct DifficultyPart {
    ModelChart chart;
    SongMemory memory;
    ModelTimings timings;
};

DifficultyPart chartDifficulty(const SongFeatures& features, Difficulty difficulty, const ChartRequest& request, LoadedModel& model,
                               GenerationContext& context) {
    const DifficultySpec spec = chartSpec(model.manifest, difficulty, request.densityOf(difficulty));
    ChartedSong song =
        chartSong(features, spec, model.manifest, model.notes, context, seedFor(request, difficulty, Drawing::Notes), request.continuation);
    context.reportProgress("Writing notes", 1);
    return DifficultyPart{std::move(song.chart), std::move(song.memory), context.timings};
}

void addDifficultyExtras(DifficultyPart& part, Difficulty difficulty, const ChartRequest& request, int songFrames, LoadedModel& model,
                         const CancellationToken& cancellation) {
    const DifficultySpec spec = chartSpec(model.manifest, difficulty, request.densityOf(difficulty));
    const ExtraSwitches switches = bothOn(request.extras, spec.extras);
    if (!switches.arcs && !switches.chains && !switches.bombs && !switches.walls) {
        return;
    }
    const Stopwatch stopwatch(part.timings.extrasSeconds);
    part.chart.extras = addExtras(part.chart.instants, spec.difficulty, part.memory, songFrames, switches, request.amounts, model.manifest,
                                  model.extras, cancellation, seedFor(request, difficulty, Drawing::Extras));
}

// The light show follows what the encoder heard for the hardest difficulty.
std::vector<LightEvent> lightHardest(std::vector<DifficultyPart>& parts, const ChartRequest& request, int songFrames, const SongPlan& plan,
                                     LoadedModel& model, GenerationContext& context) {
    const Stopwatch stopwatch(context.timings.lightsSeconds);
    const std::vector<Difficulty>& difficulties = request.difficulties;
    const auto hardest = std::max_element(difficulties.begin(), difficulties.end()) - difficulties.begin();
    return lightSong(parts[hardest].memory, songFrames, plan, model.manifest, model.lights, context.cancellation,
                     seedFor(request, difficulties[hardest], Drawing::Lights));
}

}

LoadedModel::LoadedModel(const ModelOptions& options)
    : options(options),
      manifest(readManifest(options.directory / "manifest.json")),
      notes(options.directory, options.quantized, options.threadCount),
      lights(options.directory, "lights", options.quantized, options.threadCount),
      extras(options.directory, "extras", options.quantized, options.threadCount) {}

SongCharts chartAll(const SongFeatures& features, const ChartRequest& request, LoadedModel& model, GenerationContext& context) {
    CombinedProgress progress(request.difficulties.size(), context.reportProgress);
    std::vector<DifficultyPart> parts(request.difficulties.size());
    runInParallel(parts.size(), model.options.parallelDifficulties, [&](std::size_t index) {
        GenerationContext part{context.cancellation, progress.callback(index), {}};
        parts[index] = chartDifficulty(features, request.difficulties[index], request, model, part);
    });

    const int framesPerSecond = model.manifest.audio.framesPerSecond;
    const std::vector<int> beats = trackBeats(parts.front().chart.beatProbabilities, framesPerSecond);
    SongCharts song{
        .charts = {},
        .lightShow = {},
        .plan = planSong({features.values, features.bands(), features.melBands, framesPerSecond}, beats),
    };
    context.reportProgress("Setting the lights", chartingEnd);
    // Neither the lights nor the extras of a difficulty look at the others.
    const std::size_t lightsTask = parts.size();
    runInParallel(parts.size() + 1, model.options.parallelDifficulties + 1, [&](std::size_t index) {
        if (index < lightsTask) {
            addDifficultyExtras(parts[index], request.difficulties[index], request, features.frameCount, model, context.cancellation);
            return;
        }
        if (request.extras.lights) {
            song.lightShow = lightHardest(parts, request, features.frameCount, song.plan, model, context);
        }
    });
    for (DifficultyPart& part : parts) {
        song.charts.push_back(std::move(part.chart));
        context.timings.encoderSeconds += part.timings.encoderSeconds;
        context.timings.decoderSeconds += part.timings.decoderSeconds;
        context.timings.extrasSeconds += part.timings.extrasSeconds;
    }
    return song;
}

}
