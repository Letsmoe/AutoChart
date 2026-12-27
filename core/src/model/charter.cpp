#include "model/charter.hpp"

#include "autochart/parallel.hpp"
#include "model/note_sampler.hpp"
#include "model/stopwatch.hpp"

#include <algorithm>
#include <future>
#include <span>

namespace autochart {
namespace {

// Examples may ask for this much fewer or more notes than the difficulty has.
constexpr double sparsestShare = 0.5;
constexpr double densestShare = 1.5;

std::optional<Note>& noteOf(Instant& instant, Hand hand) {
    if (hand == Hand::Left) {
        return instant.left;
    }
    return instant.right;
}

const std::optional<Note>& noteOf(const Instant& instant, Hand hand) {
    if (hand == Hand::Left) {
        return instant.left;
    }
    return instant.right;
}

Continuation wholeSong(int frameCount) {
    return Continuation{.given = {}, .firstFrame = 0, .endFrame = frameCount, .examples = {}, .instantsPerSecond = {}};
}

class SongCharter {
public:
    SongCharter(const SongFeatures& features, Difficulty difficulty, const Manifest& manifest, OnnxGraphs& graphs,
                GenerationContext& context, unsigned seed, const Continuation& part)
        : features(features),
          difficulty(difficulty),
          manifest(manifest),
          spec(manifest.difficulties[static_cast<std::size_t>(difficulty)]),
          graphs(graphs),
          context(context),
          part(part),
          upcoming(this->part.given),
          instantsPerSecond(std::clamp(part.instantsPerSecond.value_or(spec.instantsPerSecond), sparsestShare * spec.instantsPerSecond,
                                       densestShare * spec.instantsPerSecond)),
          sampler(manifest.sampling, seed, NoteStyle(part.examples)),
          mask(spec.playability),
          chart{.instants = {}, .onsetProbabilities = {}, .beatProbabilities = {}, .framesPerSecond = manifest.audio.framesPerSecond} {}

    ChartedSong run() {
        std::future<EncodedWindow> nextWindow = encodeAhead(0);
        for (int windowStart = 0; windowStart < features.frameCount; windowStart += manifest.windows.windowFrames) {
            context.cancellation.throwIfCancelled();
            context.reportProgress("Writing notes", static_cast<double>(windowStart) / features.frameCount);
            EncodedWindow window = nextWindow.get();
            nextWindow = encodeAhead(windowStart + manifest.windows.windowFrames);
            chartWindow(window, windowStart);
        }
        return ChartedSong{std::move(chart), std::move(memory)};
    }

private:
    // Encodes a window while the notes of the one before it are chosen. Empty behind the song's end.
    std::future<EncodedWindow> encodeAhead(int windowStart) {
        if (windowStart >= features.frameCount) {
            return {};
        }
        return std::async(besideCaller(), [this, windowStart] { return encodeWindow(windowStart); });
    }

    void chartWindow(EncodedWindow& window, int windowStart) {
        appendWindowFrames(chart.onsetProbabilities, window.onsetProbabilities, windowStart);
        appendWindowFrames(chart.beatProbabilities, window.beatProbabilities, windowStart);

        const int windowEnd = windowStart + manifest.windows.windowFrames;
        keepGiven(std::min(part.firstFrame, windowEnd));
        const std::vector<int> frames = instantFrames(window, windowStart);
        if (!frames.empty()) {
            chooseNotes(window, windowStart, frames);
        }
        if (windowEnd >= part.endFrame) {
            leadToGiven(Hand::Left);
            leadToGiven(Hand::Right);
            keepGiven(windowEnd);
        }
        memory.push_back(std::move(window.memory));
    }

    // Takes the given notes before the frame into the chart.
    void keepGiven(int endFrame) {
        while (!upcoming.empty() && upcoming.front().frame < endFrame) {
            const Instant& instant = upcoming.front();
            chart.instants.push_back(instant);
            recordCuts(mask, instant);
            upcoming = upcoming.subspan(1);
        }
    }

    void recordCuts(PlayabilityMask& cuts, const Instant& instant) const {
        for (Hand hand : {Hand::Left, Hand::Right}) {
            if (noteOf(instant, hand)) {
                cuts.record(hand, *noteOf(instant, hand), secondsAt(instant.frame));
            }
        }
    }

    // Drops the hand's last new notes as long as its next given one could not be cut after them.
    void leadToGiven(Hand hand) {
        const auto next = std::ranges::find_if(upcoming, [&](const Instant& instant) { return noteOf(instant, hand).has_value(); });
        if (next == upcoming.end()) {
            return;
        }
        const int nearFrame = next->frame - static_cast<int>(spec.playability.resetFreeSeconds * manifest.audio.framesPerSecond);
        while (!isPlayableNow(hand, *next) && dropLastNew(hand, nearFrame)) {
        }
    }

    bool isPlayableNow(Hand hand, const Instant& next) const {
        PlayabilityMask cuts(spec.playability);
        for (const Instant& instant : chart.instants) {
            recordCuts(cuts, instant);
        }
        return cuts.allows(hand, *noteOf(next, hand), secondsAt(next.frame), std::nullopt);
    }

    // Whether there was one from the frame on.
    bool dropLastNew(Hand hand, int fromFrame) {
        const auto last = std::find_if(chart.instants.rbegin(), chart.instants.rend(),
                                       [&](const Instant& instant) { return noteOf(instant, hand).has_value(); });
        if (last == chart.instants.rend() || last->frame < std::max(fromFrame, part.firstFrame)) {
            return false;
        }
        noteOf(*last, hand).reset();
        std::erase_if(chart.instants, [](const Instant& instant) { return !instant.left && !instant.right; });
        return true;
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
        return graphs.encode(input, features.bands(), static_cast<float>(instantsPerSecond));
    }

    int songFramesFrom(int windowStart) const {
        return std::min(manifest.windows.windowFrames, features.frameCount - windowStart);
    }

    // Counted from the window start.
    std::vector<int> instantFrames(const EncodedWindow& window, int windowStart) const {
        InstantSelection selection{
            .instantsPerSecond = instantsPerSecond,
            .minSpacingFrames = spec.minSpacingFrames,
            .firstFrame = std::max({0, manifest.leadInFrames - windowStart, part.firstFrame - windowStart}),
            .endFrame = std::min(songFramesFrom(windowStart), part.endFrame - windowStart),
            .previousFrame = std::nullopt,
            .framesPerSecond = manifest.audio.framesPerSecond,
        };
        if (!chart.instants.empty()) {
            selection.previousFrame = chart.instants.back().frame - windowStart;
        }
        if (!upcoming.empty()) {
            selection.endFrame = std::min(selection.endFrame, upcoming.front().frame - spec.minSpacingFrames + 1 - windowStart);
        }
        const OnsetWindow onsetWindow{manifest.windows.marginFrames, manifest.windows.windowFrames};
        return selectInstantFrames(onsetPeaks(window.onsetProbabilities, onsetWindow, manifest.onsetPeaks), selection, manifest.onsetPeaks);
    }

    // The given notes that lie in the window before the new ones.
    std::vector<int> tokensOfWindow(int windowStart) const {
        std::vector<int> tokens;
        for (const Instant& instant : chart.instants) {
            if (instant.frame < windowStart) {
                continue;
            }
            tokens.push_back(manifest.tokens.timeBase + instant.frame - windowStart);
            tokens.push_back(handToken(manifest.tokens, Hand::Left, instant.left));
            tokens.push_back(handToken(manifest.tokens, Hand::Right, instant.right));
        }
        return tokens;
    }

    void chooseNotes(EncodedWindow& window, int windowStart, const std::vector<int>& frames) {
        const Stopwatch stopwatch(context.timings.decoderSeconds);
        const std::vector<int> present = tokensOfWindow(windowStart);
        const int promptBudget =
            manifest.windows.maxSequenceTokens - tokensPerInstant * static_cast<int>(frames.size()) - static_cast<int>(present.size());
        // The sequence's tokens that the decoder has not read yet.
        std::vector<int> unread = promptTokens(manifest.tokens, chart.instants, windowStart, difficulty, promptBudget);
        unread.insert(unread.end(), present.begin(), present.end());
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
    Continuation part;
    // The given notes that are not in the chart yet.
    std::span<const Instant> upcoming;
    double instantsPerSecond;
    NoteSampler sampler;
    PlayabilityMask mask;
    ModelChart chart;
    SongMemory memory;
};

}

ChartedSong chartSong(const SongFeatures& features, Difficulty difficulty, const Manifest& manifest, OnnxGraphs& graphs,
                      GenerationContext& context, unsigned seed, const std::optional<Continuation>& continuation) {
    const Continuation part = continuation.value_or(wholeSong(features.frameCount));
    return SongCharter(features, difficulty, manifest, graphs, context, seed, part).run();
}

}
