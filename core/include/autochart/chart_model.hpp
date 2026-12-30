#pragma once

#include "autochart/audio.hpp"
#include "autochart/cancellation.hpp"
#include "autochart/chart.hpp"
#include "autochart/extras.hpp"
#include "autochart/light_show.hpp"
#include "autochart/song_plan.hpp"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace autochart {

using ProgressCallback = std::function<void(const std::string& stage, double fraction)>;

struct ModelDescription {
    std::string name;
    std::string version;
};

struct ModelChart {
    std::vector<Instant> instants;
    ChartExtras extras;
    // How sure the model is that notes, or a beat, come at each frame of the song.
    std::vector<float> onsetProbabilities;
    std::vector<float> beatProbabilities;
    int framesPerSecond = 100;
};

// Notes only for a span of the song, in between given ones.
struct Continuation {
    // The notes outside the span, in time order. They stay as they are.
    std::vector<Instant> given;
    int firstFrame = 0;
    int endFrame = 0;
    // Notes whose style the new ones follow. Their frames do not matter.
    std::vector<Instant> examples;
    // The chart's own if it is missing.
    std::optional<double> instantsPerSecond;
};

struct ChartRequest {
    std::vector<Difficulty> difficulties;
    // Difficulties that a kind of extras does not suit go without it.
    ExtraSwitches extras;
    // The same seed gives a song the same notes again, whatever its extras.
    unsigned seed = 0;
    ExtraAmounts amounts{};
    // The whole song is charted if it is missing.
    std::optional<Continuation> continuation;
    // From minDensity to maxDensity. A difficulty that is missing has its own.
    std::map<Difficulty, double> densities;

    std::optional<double> densityOf(Difficulty difficulty) const {
        const auto density = densities.find(difficulty);
        if (density == densities.end()) {
            return std::nullopt;
        }
        return density->second;
    }
};

struct SongCharts {
    // One per requested difficulty, in the same order.
    std::vector<ModelChart> charts;
    // In time order. Empty if lights are switched off.
    std::vector<LightEvent> lightShow;
    SongPlan plan;
};

// Encoder, decoder and extras times are summed over difficulties, which may run at the same time.
struct ModelTimings {
    double resampleSeconds = 0;
    double melSeconds = 0;
    double encoderSeconds = 0;
    double decoderSeconds = 0;
    double extrasSeconds = 0;
    double lightsSeconds = 0;
};

struct GenerationContext {
    const CancellationToken& cancellation;
    ProgressCallback reportProgress;
    ModelTimings timings;
};

// Turns a song into charts.
class ChartModel {
public:
    virtual ~ChartModel() = default;
    virtual ModelDescription description() const = 0;
    virtual SongCharts generate(const StereoAudio& audio, const ChartRequest& request, GenerationContext& context) = 0;
};

struct ModelOptions {
    std::filesystem::path directory;
    bool quantized = true;
    // Threads inside one model run.
    int threadCount = 2;
    int parallelDifficulties = 1;
};

std::unique_ptr<ChartModel> loadChartModel(const ModelOptions& options);

}
