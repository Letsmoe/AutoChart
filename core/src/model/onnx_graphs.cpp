#include "model/onnx_graphs.hpp"

#include "model/onnx_session.hpp"

#include <array>
#include <string>

namespace autochart {
namespace {

// A second handle onto a tensor's data, which the source keeps owning.
Ort::Value borrowedView(Ort::Value& source) {
    const std::vector<int64_t> shape = source.GetTensorTypeAndShapeInfo().GetShape();
    const std::size_t count = source.GetTensorTypeAndShapeInfo().GetElementCount();
    return borrowedTensor<float>({source.GetTensorMutableData<float>(), count}, shape);
}

// Like the cross-attention cache, but holding no positions yet.
Ort::Value emptyCacheLike(const Ort::Value& crossCache) {
    constexpr std::size_t positionDimension = 3;
    std::vector<int64_t> shape = crossCache.GetTensorTypeAndShapeInfo().GetShape();
    shape[positionDimension] = 0;
    Ort::AllocatorWithDefaultOptions allocator;
    return Ort::Value::CreateTensor<float>(allocator, shape.data(), shape.size());
}

}

OnnxGraphs::OnnxGraphs(const std::filesystem::path& directory, bool quantized, int threadCount)
    : features(nullptr), encoder(nullptr), decoder(nullptr) {
    std::string suffix = ".onnx";
    if (quantized) {
        suffix = "_int8.onnx";
    }
    features = createSession(directory / "features.onnx", threadCount);
    encoder = createSession(directory / ("encoder" + suffix), threadCount);
    decoder = createSession(directory / ("decoder" + suffix), threadCount);
}

void OnnxGraphs::appendFeatures(std::span<float> stereoSamples, std::vector<float>& featureValues) {
    const std::array<int64_t, 2> shape{2, static_cast<int64_t>(stereoSamples.size()) / 2};
    const std::array<Ort::Value, 1> inputs{borrowedTensor<float>(stereoSamples, shape)};
    const std::vector<Ort::Value> outputs = run(features, std::array{"stereo"}, inputs, std::array{"features"});
    const std::span<const float> frames = valuesOf(outputs[0]);
    featureValues.insert(featureValues.end(), frames.begin(), frames.end());
}

EncodedWindow OnnxGraphs::encode(std::span<float> featureWindow, int bands, float instantsPerSecond) {
    const std::array<int64_t, 3> featureShape{1, static_cast<int64_t>(featureWindow.size()) / bands, bands};
    const std::array<int64_t, 1> densityShape{1};
    const std::array<Ort::Value, 2> inputs{borrowedTensor<float>(featureWindow, featureShape),
                                           borrowedTensor<float>({&instantsPerSecond, 1}, densityShape)};
    std::vector<Ort::Value> outputs = run(encoder, std::array{"features", "density"}, inputs,
                                          std::array{"onset_probabilities", "beat_probabilities", "cross_keys", "cross_values", "memory"});
    return EncodedWindow{
        .onsetProbabilities = copyOf(outputs[0]),
        .beatProbabilities = copyOf(outputs[1]),
        .memory = copyOf(outputs[4]),
        .crossKeys = std::move(outputs[2]),
        .crossValues = std::move(outputs[3]),
    };
}

std::vector<float> OnnxGraphs::decode(EncodedWindow& window, DecoderCache& cache, std::span<const int> tokens) {
    if (!cache.keys) {
        cache.keys = emptyCacheLike(window.crossKeys);
        cache.values = emptyCacheLike(window.crossValues);
    }
    std::vector<int64_t> tokenIds(tokens.begin(), tokens.end());
    const std::array<int64_t, 2> tokenShape{1, static_cast<int64_t>(tokenIds.size())};
    const std::array<Ort::Value, 5> inputs{borrowedTensor<int64_t>(tokenIds, tokenShape), borrowedView(cache.keys),
                                           borrowedView(cache.values), borrowedView(window.crossKeys), borrowedView(window.crossValues)};
    std::vector<Ort::Value> outputs = run(decoder, std::array{"token_ids", "past_keys", "past_values", "cross_keys", "cross_values"},
                                          inputs, std::array{"logits", "keys", "values"});
    cache.keys = std::move(outputs[1]);
    cache.values = std::move(outputs[2]);

    const std::span<const float> logits = valuesOf(outputs[0]);
    const std::span<const float> last = logits.last(logits.size() / tokenIds.size());
    return {last.begin(), last.end()};
}

}
