#include "model/song_features.hpp"

#include "autochart/parallel.hpp"
#include "autochart/resampler.hpp"

#include <algorithm>
#include <mutex>
#include <numbers>

namespace autochart {
namespace {

constexpr int framesPerChunk = 1000;

// Appends the samples from start on; positions outside the song are zero.
void appendPadded(std::vector<float>& chunk, const std::vector<float>& samples, long long start, long long count) {
    const std::size_t chunkStart = chunk.size();
    chunk.resize(chunkStart + count, 0.0f);
    const long long copyStart = std::max(0LL, start);
    const long long copyEnd = std::min<long long>(samples.size(), start + count);
    if (copyEnd > copyStart) {
        std::copy(samples.begin() + copyStart, samples.begin() + copyEnd, chunk.begin() + chunkStart + (copyStart - start));
    }
}

// Both channels' samples under the chunk's frames. Frame i is centred on sample i * hopLength.
std::vector<float> stereoChunk(const StereoAudio& audio, const AudioSpec& spec, int firstFrame, int chunkFrames) {
    const long long start = static_cast<long long>(firstFrame) * spec.hopLength - spec.fftSize / 2;
    const long long count = static_cast<long long>(chunkFrames - 1) * spec.hopLength + spec.fftSize;
    std::vector<float> chunk;
    chunk.reserve(2 * count);
    appendPadded(chunk, audio.left, start, count);
    appendPadded(chunk, audio.right, start, count);
    return chunk;
}

}

StereoAudio trainingAudio(const StereoAudio& audio, int sampleRate, const CancellationToken& cancellation) {
    const Resampler resampler(audio.sampleRate, sampleRate);
    StereoAudio result{.sampleRate = sampleRate, .channelCount = audio.channelCount, .left = {}, .right = {}};
    if (audio.channelCount == 1) {
        result.left = resampler.resample(audio.left, cancellation);
        for (float& sample : result.left) {
            sample /= std::numbers::sqrt2_v<float>;
        }
        result.right = result.left;
        return result;
    }
    runInParallel(2, 2, [&](std::size_t channel) {
        if (channel == 0) {
            result.left = resampler.resample(audio.left, cancellation);
            return;
        }
        result.right = resampler.resample(audio.right, cancellation);
    });
    return result;
}

std::vector<float> SongFeatures::span(int firstFrame, int spanFrames) const {
    std::vector<float> result(static_cast<std::size_t>(spanFrames) * bands(), 0.0f);
    for (int index = 0; index < spanFrames; index++) {
        const int frame = firstFrame + index;
        const auto target = result.begin() + static_cast<std::size_t>(index) * bands();
        if (frame < 0 || frame >= frameCount) {
            std::fill_n(target, melBands, silentMel);
            continue;
        }
        std::copy_n(values.begin() + static_cast<std::size_t>(frame) * bands(), bands(), target);
    }
    return result;
}

SongFeatures computeFeatures(const StereoAudio& audio, const AudioSpec& spec, OnnxGraphs& graphs, int workerCount,
                             GenerationContext& context) {
    SongFeatures features{
        .values = {},
        .frameCount = static_cast<int>(audio.left.size() / spec.hopLength) + 1,
        .melBands = spec.melBands,
        .balanceBands = spec.balanceBands,
        .silentMel = spec.silentMel,
    };
    features.values.resize(static_cast<std::size_t>(features.frameCount) * features.bands());

    const int chunkCount = (features.frameCount + framesPerChunk - 1) / framesPerChunk;
    std::mutex progressMutex;
    int finishedChunks = 0;
    runInParallel(chunkCount, workerCount, [&](std::size_t index) {
        context.cancellation.throwIfCancelled();
        const int firstFrame = static_cast<int>(index) * framesPerChunk;
        std::vector<float> chunk = stereoChunk(audio, spec, firstFrame, std::min(framesPerChunk, features.frameCount - firstFrame));
        const std::vector<float> heard = graphs.listen(chunk);
        std::copy(heard.begin(), heard.end(), features.values.begin() + static_cast<std::ptrdiff_t>(firstFrame) * features.bands());

        const std::lock_guard lock(progressMutex);
        finishedChunks++;
        context.reportProgress("Listening to the song", 0.05 + 0.15 * finishedChunks / chunkCount);
    });
    return features;
}

}
