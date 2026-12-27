#include "autochart/chart_model.hpp"

#include "autochart/errors.hpp"
#include "model/song_charter.hpp"
#include "model/stopwatch.hpp"

namespace autochart {
namespace {

class BeatSaberModel : public ChartModel {
public:
    explicit BeatSaberModel(const ModelOptions& options) : model(options) {}

    ModelDescription description() const override {
        std::string variant = "float";
        if (model.options.quantized) {
            variant = "int8";
        }
        return ModelDescription{.name = "beat-saber-model", .version = model.manifest.modelVersion + "-" + variant};
    }

    SongCharts generate(const StereoAudio& audio, const ChartRequest& request, GenerationContext& context) override {
        context.reportProgress("Preparing the audio", 0.0);
        const SongFeatures features = songFeatures(resampled(audio, context), context);
        return chartAll(features, request, model, context);
    }

private:
    StereoAudio resampled(const StereoAudio& audio, GenerationContext& context) {
        const Stopwatch stopwatch(context.timings.resampleSeconds);
        return trainingAudio(audio, model.manifest.audio.sampleRate, context.cancellation);
    }

    SongFeatures songFeatures(const StereoAudio& modelAudio, GenerationContext& context) {
        const Stopwatch stopwatch(context.timings.melSeconds);
        return computeFeatures(modelAudio, model.manifest.audio, model.notes, model.options.threadCount, context);
    }

    LoadedModel model;
};

}

std::unique_ptr<ChartModel> loadChartModel(const ModelOptions& options) {
    try {
        return std::make_unique<BeatSaberModel>(options);
    } catch (const Ort::Exception& failure) {
        throw UserError(std::string("The model could not be loaded. Reinstall the mod. (") + failure.what() + ")");
    }
}

}
