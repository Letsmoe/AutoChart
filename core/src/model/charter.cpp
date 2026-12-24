#include "model/charter.hpp"

#include "model/note_sampler.hpp"
#include "model/stopwatch.hpp"

#include <algorithm>

namespace autochart {
namespace {

class SongCharter {
public:
    SongCharter(const SongFeatures& features, Difficulty difficulty, const Manifest& manifest, OnnxGraphs& graphs,
                GenerationContext& context, unsigned seed)
        : features(features),
          difficulty(difficulty),
          manifest(manifest),
          spec(manifest.difficulties[static_cast<std::size_t>(difficulty)]),
          graphs(graphs),
          context(context),
          sampler(manifest.sampling, seed),
          mask(spec.playability),
          chart{.instants = {}, .onsetProbabilities = {}, .beatProbabilities = {}, .framesPerSecond = manifest.audio.framesPerSecond} {}

    ChartedSong run() {
        for (int windowStart = 0; windowStart < features.frameCount; windowStart += manifest.windows.windowFrames) {
            context.cancellation.throwIfCancelled();
            context.reportProgress("Writing notes", static_cast<double>(windowStart) / features.frameCount);
            chartWindow(windowStart);
        }
        return ChartedSong{std::move(chart), std::move(memory)};
    }

private:
    void chartWindow(int windowStart) {
        EncodedWindow window = encodeWindow(windowStart);
        appendWindowFrames(chart.onsetProbabilities, window.onsetProbabilities, windowStart);
        appendWindowFrames(chart.beatProbabilities, window.beatProbabilities, windowStart);

        const std::vector<int> frames = instantFrames(window, windowStart);
        if (!frames.empty()) {
            chooseNotes(window, windowStart, frames);
        }
        memory.push_back(std::move(window.memory));
    }

    // Leaves out the margins and what lies behind the song's end.
    void appendWindowFrames(std::vector<float>& song, const std::vector<float>& encoderFrames, int windowStart) const {
        const auto first = encoderFrames.begin() + manifest.windows.marginFrames;
        song.insert(song.end(), first, first + songFramesFrom(windowStart));
    }

    EncodedWindow encodeWindow(int windowStart) {
        const Stopwatch stopwatch(context.timings.encoderSeconds);
        const int margin = manifest.windows.marginFrames;
        std::vector<float> input = features.span(windowStart - margin, manifest.windows.windowFrames + 2 * margin);
        return graphs.encode(input, features.bands(), static_cast<float>(spec.instantsPerSecond));
    }

    int songFramesFrom(int windowStart) const {
        return std::min(manifest.windows.windowFrames, features.frameCount - windowStart);
    }

    // Counted from the window start.
    std::vector<int> instantFrames(const EncodedWindow& window, int windowStart) const {
        InstantSelection selection{
            .instantsPerSecond = spec.instantsPerSecond,
            .minSpacingFrames = spec.minSpacingFrames,
            .firstFrame = std::max(0, manifest.leadInFrames - windowStart),
            .endFrame = songFramesFrom(windowStart),
            .previousFrame = std::nullopt,
            .framesPerSecond = manifest.audio.framesPerSecond,
        };
        if (!chart.instants.empty()) {
            selection.previousFrame = chart.instants.back().frame - windowStart;
        }
        const OnsetWindow onsetWindow{manifest.windows.marginFrames, manifest.windows.windowFrames};
        return selectInstantFrames(onsetPeaks(window.onsetProbabilities, onsetWindow, manifest.onsetPeaks), selection, manifest.onsetPeaks);
    }

    void chooseNotes(EncodedWindow& window, int windowStart, const std::vector<int>& frames) {
        const Stopwatch stopwatch(context.timings.decoderSeconds);
        const int promptBudget = manifest.windows.maxSequenceTokens - tokensPerInstant * static_cast<int>(frames.size());
        // The sequence's tokens that the decoder has not read yet.
        std::vector<int> unread = promptTokens(manifest.tokens, chart.instants, windowStart, difficulty, promptBudget);
        DecoderCache cache;

        for (int frame : frames) {
            context.cancellation.throwIfCancelled();
            const double timeSeconds = secondsAt(windowStart + frame);
            if (!mask.isReady(Hand::Left, timeSeconds) && !mask.isReady(Hand::Right, timeSeconds)) {
                continue;
            }
            unread.push_back(manifest.tokens.timeBase + frame);
            Instant instant{.frame = windowStart + frame, .left = {}, .right = {}};
            instant.left = chooseNote(graphs.decode(window, cache, unread), Hand::Left, instant);
            unread = {handToken(manifest.tokens, Hand::Left, instant.left)};
            instant.right = chooseNote(graphs.decode(window, cache, unread), Hand::Right, instant);
            unread = {handToken(manifest.tokens, Hand::Right, instant.right)};
            chart.instants.push_back(instant);
        }
    }

    double secondsAt(int frame) const {
        return static_cast<double>(frame) / manifest.audio.framesPerSecond;
    }

    // The left hand is chosen first and the right one avoids it. One of them has to cut: the left may rest
    // when the right is ready to, the right when the left did.
    std::optional<Note> chooseNote(const std::vector<float>& scores, Hand hand, const Instant& instant) {
        const double timeSeconds = secondsAt(instant.frame);
        const HandChoice choice{
            .hand = hand,
            .timeSeconds = timeSeconds,
            .otherHandNote = instant.left,
            .mayRest = instant.left.has_value() || (hand == Hand::Left && mask.isReady(Hand::Right, timeSeconds)),
        };
        const std::optional<Note> note = sampler.sample(scores, choice, mask);
        if (note) {
            mask.record(hand, *note, choice.timeSeconds);
        }
        return note;
    }

    const SongFeatures& features;
    Difficulty difficulty;
    const Manifest& manifest;
    const DifficultySpec& spec;
    OnnxGraphs& graphs;
    GenerationContext& context;
    NoteSampler sampler;
    PlayabilityMask mask;
    ModelChart chart;
    SongMemory memory;
};

}

ChartedSong chartSong(const SongFeatures& features, Difficulty difficulty, const Manifest& manifest, OnnxGraphs& graphs,
                      GenerationContext& context, unsigned seed) {
    return SongCharter(features, difficulty, manifest, graphs, context, seed).run();
}

}
