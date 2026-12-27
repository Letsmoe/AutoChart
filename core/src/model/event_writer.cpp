#include "model/event_writer.hpp"

#include "autochart/extra_rules.hpp"
#include "autochart/light_director.hpp"
#include "autochart/tokens.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

namespace autochart {
namespace {

// The model does not tell longer gaps apart, nor a longer one from none.
constexpr int maxGapFrames = 400;
// Bombs and walls this close to a note happen with it.
constexpr int sameMomentFrames = 2;
// A resting hand, or any note.
constexpr int handChoiceCount = 1 + rowCount * columnCount * directionCount;
constexpr std::array<Hand, 2> hands{Hand::Left, Hand::Right};

constexpr int ringSpinSlot = lightGroupCount;
constexpr int ringZoomSlot = lightGroupCount + 1;

// The slots of a moment's extras: one per hand or side, except one per cell for bombs.
constexpr int firstArcSlot = 0;
constexpr int firstChainSlot = 2;
constexpr int firstBombSlot = 4;
constexpr int firstWallSlot = firstBombSlot + rowCount * columnCount;

// What the full amount of an extra adds to its scores.
constexpr double fullArcScore = 3;
constexpr double fullChainScore = 5;

struct SongEvents {
    std::vector<EventWindow> windows;
    // Of the moment probability.
    std::vector<OnsetPeak> peaks;
};

using WindowInput = std::function<ChartInput(int windowStart)>;

SongEvents readSong(SongMemory& memory, int songFrames, const Manifest& manifest, const EventSpec& spec, EventGraphs& graphs,
                    const WindowInput& chartInput, const CancellationToken& cancellation) {
    const WindowSpec& windowSpec = manifest.windows;
    SongEvents events;
    // A silent frame at each end lets the first and the last one be peaks.
    std::vector<float> probabilities{0};
    for (std::size_t index = 0; index < memory.size(); index++) {
        cancellation.throwIfCancelled();
        const int windowStart = static_cast<int>(index) * windowSpec.windowFrames;
        ChartInput chart = chartInput(windowStart);
        events.windows.push_back(graphs.readWindow(memory[index], chart));
        const auto first = events.windows.back().momentProbabilities.begin() + windowSpec.marginFrames;
        probabilities.insert(probabilities.end(), first, first + std::min(windowSpec.windowFrames, songFrames - windowStart));
    }
    probabilities.push_back(0);

    const OnsetPeakSpec peakSpec{.threshold = spec.threshold, .floor = spec.threshold, .minGapFrames = spec.minGapFrames};
    events.peaks = onsetPeaks(probabilities, OnsetWindow{.marginFrames = 1, .windowFrames = songFrames}, peakSpec);
    return events;
}

// The model's description of the music around a frame.
std::vector<float> contextAt(const std::vector<EventWindow>& windows, int frame, const WindowSpec& spec) {
    const std::vector<float>& context = windows[frame / spec.windowFrames].context;
    const int positionCount = (spec.windowFrames + 2 * spec.marginFrames) / spec.encoderStride;
    const std::size_t width = context.size() / positionCount;
    const auto first = context.begin() + (spec.marginFrames + frame % spec.windowFrames) / spec.encoderStride * width;
    return {first, first + width};
}

// Frames since the last and until the next moment.
std::vector<float> momentGaps(const std::vector<int>& frames, std::size_t index) {
    int sinceLast = maxGapFrames;
    int untilNext = maxGapFrames;
    if (index > 0) {
        sinceLast = std::min(maxGapFrames, frames[index] - frames[index - 1]);
    }
    if (index + 1 < frames.size()) {
        untilNext = std::min(maxGapFrames, frames[index + 1] - frames[index]);
    }
    return {static_cast<float>(sinceLast), static_cast<float>(untilNext)};
}

// Walks through a song's moments in order; the model remembers what it chose.
class MomentWalk {
public:
    MomentWalk(const EventSpec& spec, EventGraphs& graphs, unsigned seed)
        : graphs(graphs), sampler(spec, seed), bases(spec.slotBases()), previous(bases.begin(), bases.end()), state(spec.stateWidth) {}

    void favour(int slot, float score) {
        sampler.favour(slot, score);
    }

    std::vector<int> choose(std::vector<float> context, std::vector<float> gapFrames, ChartInput chart, const SlotPermission& isAllowed,
                            const SlotObserver& onTaken) {
        EventStep step{std::move(context), previous, std::move(gapFrames), std::move(chart)};
        const std::vector<int> choices = sampler.sample(graphs.step(step, state), isAllowed, onTaken);
        for (std::size_t slot = 0; slot < choices.size(); slot++) {
            previous[slot] = bases[slot] + choices[slot];
        }
        return choices;
    }

private:
    EventGraphs& graphs;
    EventSampler sampler;
    std::vector<int> bases;
    std::vector<int64_t> previous;
    std::vector<float> state;
};

// The game's value of a light group's choice: off, then blue and red as on, flash and fade.
int chosenLightValue(int choice) {
    constexpr std::array<int, 8> values{0, 0, 1, 2, 3, 5, 6, 7};
    return values[choice];
}

LightEvent lightEvent(int frame, int slot, int choice, const std::vector<int>& laserSpeeds) {
    if (slot < lightGroupCount) {
        return LightEvent{frame, slot, chosenLightValue(choice)};
    }
    if (slot == ringSpinSlot) {
        return LightEvent{frame, RingSpin, 0};
    }
    if (slot == ringZoomSlot) {
        return LightEvent{frame, RingZoom, 0};
    }
    return LightEvent{frame, LeftLaserSpeed + slot - ringZoomSlot - 1, laserSpeeds[choice - 1]};
}

const std::optional<Note>& noteOf(const Instant& instant, Hand hand) {
    if (hand == Hand::Left) {
        return instant.left;
    }
    return instant.right;
}

int choiceOf(const Note& note) {
    return 1 + noteIndex(note);
}

// One hand's notes, to look up which surround a moment.
class HandNotes {
public:
    HandNotes(const std::vector<Instant>& instants, Hand hand) {
        for (const Instant& instant : instants) {
            if (const std::optional<Note>& note = noteOf(instant, hand)) {
                frames.push_back(instant.frame);
                choices.push_back(choiceOf(*note));
            }
        }
    }

    // The choices at the frame and after it, 0 for none.
    std::array<int, 2> around(int frame) const {
        const std::size_t here = firstFrom(frame);
        std::array<int, 2> found{0, 0};
        std::size_t next = here;
        if (here < frames.size() && frames[here] == frame) {
            found[0] = choices[here];
            next++;
        }
        if (next < frames.size()) {
            found[1] = choices[next];
        }
        return found;
    }

    // Frames since the last note and until the next one.
    std::array<int, 2> gaps(int frame) const {
        const std::size_t here = firstFrom(frame);
        const std::size_t next = firstFrom(frame + 1);
        std::array<int, 2> found{maxGapFrames, maxGapFrames};
        if (here > 0) {
            found[0] = std::min(maxGapFrames, frame - frames[here - 1]);
        }
        if (next < frames.size()) {
            found[1] = std::min(maxGapFrames, frames[next] - frame);
        }
        return found;
    }

private:
    std::size_t firstFrom(int frame) const {
        return std::lower_bound(frames.begin(), frames.end(), frame) - frames.begin();
    }

    std::vector<int> frames;
    std::vector<int> choices;
};

struct ExtraMoments {
    std::vector<int> frames;
    // The chart's instant at each moment, if there is one.
    std::vector<std::optional<std::size_t>> instants;
};

class ExtrasWriter {
public:
    ExtrasWriter(const std::vector<Instant>& instants, Difficulty difficulty, int songFrames, const ExtraSwitches& switches,
                 const ExtraAmounts& amounts, const Manifest& manifest, EventGraphs& graphs, unsigned seed)
        : instants(instants),
          difficulty(difficulty),
          songFrames(songFrames),
          switches(switches),
          manifest(manifest),
          graphs(graphs),
          handNotes{HandNotes(instants, Hand::Left), HandNotes(instants, Hand::Right)},
          rules(instants, manifest.audio.framesPerSecond),
          walk(manifest.extras, graphs, seed) {
        for (int hand = 0; hand < static_cast<int>(hands.size()); hand++) {
            walk.favour(firstArcSlot + hand, static_cast<float>(amounts.arcs * fullArcScore));
            walk.favour(firstChainSlot + hand, static_cast<float>(amounts.chains * fullChainScore));
        }
    }

    ChartExtras run(SongMemory& memory, const CancellationToken& cancellation) {
        const SongEvents events = readSong(
            memory, songFrames, manifest, manifest.extras, graphs, [this](int windowStart) { return windowInput(windowStart); },
            cancellation);
        const ExtraMoments moments = momentsWith(momentsBetweenNotes(events.peaks));
        for (std::size_t index = 0; index < moments.frames.size(); index++) {
            cancellation.throwIfCancelled();
            const int frame = moments.frames[index];
            const std::optional<std::size_t> instant = moments.instants[index];
            walk.choose(
                contextAt(events.windows, frame, manifest.windows), gapsAt(moments.frames, index), momentInput(frame),
                [&](int slot, int choice) { return isAllowed(frame, instant, slot, choice); },
                [&](int slot, int choice) { add(frame, instant, slot, choice); });
        }
        return rules.extras();
    }

private:
    std::vector<float> condition() const {
        std::vector<float> values(allDifficulties.size());
        values[static_cast<std::size_t>(difficulty)] = 1;
        for (bool isOn : {switches.arcs, switches.chains, switches.bombs, switches.walls}) {
            values.push_back(static_cast<float>(isOn));
        }
        return values;
    }

    // The notes at each encoder position of a window.
    ChartInput windowInput(int windowStart) const {
        const int firstFrame = windowStart - manifest.windows.marginFrames;
        const int frameCount = manifest.windows.windowFrames + 2 * manifest.windows.marginFrames;
        std::vector<int64_t> notes;
        for (int position = 0; position < frameCount / manifest.windows.encoderStride; position++) {
            notes.insert(notes.end(), {0, handChoiceCount});
        }
        for (const Instant& instant : instants) {
            const int frame = instant.frame - firstFrame;
            if (frame < 0 || frame >= frameCount) {
                continue;
            }
            placeNotes(instant, std::span(notes).subspan(frame / manifest.windows.encoderStride * hands.size(), hands.size()));
        }
        return ChartInput{.notes = std::move(notes), .condition = condition()};
    }

    static void placeNotes(const Instant& instant, std::span<int64_t> position) {
        for (std::size_t hand = 0; hand < hands.size(); hand++) {
            if (const std::optional<Note>& note = noteOf(instant, hands[hand])) {
                position[hand] = hand * handChoiceCount + choiceOf(*note);
            }
        }
    }

    ChartInput momentInput(int frame) const {
        std::vector<int64_t> notes;
        for (const HandNotes& hand : handNotes) {
            for (int choice : hand.around(frame)) {
                notes.push_back(static_cast<int64_t>(notes.size()) * handChoiceCount + choice);
            }
        }
        return ChartInput{.notes = std::move(notes), .condition = condition()};
    }

    std::vector<float> gapsAt(const std::vector<int>& frames, std::size_t index) const {
        std::vector<float> gaps = momentGaps(frames, index);
        for (const HandNotes& hand : handNotes) {
            for (int gap : hand.gaps(frames[index])) {
                gaps.push_back(static_cast<float>(gap));
            }
        }
        return gaps;
    }

    // Songs differ in how sure the model gets, so each takes its likeliest moments up to the usual number.
    std::vector<int> momentsBetweenNotes(std::vector<OnsetPeak> peaks) const {
        std::erase_if(peaks, [this](const OnsetPeak& peak) { return !isFree(peak.frame); });
        double momentsPerMinute = 0;
        if (switches.bombs) {
            momentsPerMinute += manifest.events.bombMomentsPerMinute;
        }
        if (switches.walls) {
            momentsPerMinute += manifest.events.wallMomentsPerMinute;
        }
        const double minutes = songFrames / (60.0 * manifest.audio.framesPerSecond);
        return strongestFrames(std::move(peaks), static_cast<std::size_t>(std::lround(momentsPerMinute * minutes)));
    }

    // All instants, and the given frames between them.
    ExtraMoments momentsWith(const std::vector<int>& framesBetween) const {
        ExtraMoments moments;
        auto between = framesBetween.begin();
        const auto addFramesBefore = [&](int endFrame) {
            for (; between != framesBetween.end() && *between < endFrame; between++) {
                moments.frames.push_back(*between);
                moments.instants.push_back(std::nullopt);
            }
        };
        for (std::size_t index = 0; index < instants.size(); index++) {
            addFramesBefore(instants[index].frame);
            moments.frames.push_back(instants[index].frame);
            moments.instants.push_back(index);
        }
        addFramesBefore(songFrames);
        return moments;
    }

    bool isFree(int frame) const {
        const auto next = std::lower_bound(instants.begin(), instants.end(), frame - sameMomentFrames,
                                           [](const Instant& instant, int limit) { return instant.frame < limit; });
        return frame >= manifest.leadInFrames && (next == instants.end() || next->frame > frame + sameMomentFrames);
    }

    bool isAllowed(int frame, std::optional<std::size_t> instant, int slot, int choice) const {
        if (slot >= firstWallSlot) {
            return switches.walls && rules.allowsWall(frame, hands[slot - firstWallSlot], wallKind(choice), wallSeconds(choice));
        }
        if (slot >= firstBombSlot) {
            const int cell = slot - firstBombSlot;
            return switches.bombs && rules.allowsBomb(frame, cell % columnCount, cell / columnCount);
        }
        if (!instant) {
            return false;
        }
        if (slot >= firstChainSlot) {
            return switches.chains && rules.allowsChain(*instant, hands[slot - firstChainSlot], choice);
        }
        return switches.arcs && rules.allowsArc(*instant, hands[slot - firstArcSlot], manifest.events.maxArcFrames);
    }

    void add(int frame, std::optional<std::size_t> instant, int slot, int choice) {
        if (slot >= firstWallSlot) {
            rules.addWall(frame, hands[slot - firstWallSlot], wallKind(choice), wallSeconds(choice));
            return;
        }
        if (slot >= firstBombSlot) {
            const int cell = slot - firstBombSlot;
            rules.addBomb(frame, cell % columnCount, cell / columnCount);
            return;
        }
        if (slot >= firstChainSlot) {
            rules.addChain(*instant, hands[slot - firstChainSlot], choice);
            return;
        }
        rules.addArc(*instant, hands[slot - firstArcSlot]);
    }

    // Wall choices count through the lengths of each kind.
    WallKind wallKind(int choice) const {
        return static_cast<WallKind>((choice - 1) / static_cast<int>(manifest.events.wallSeconds.size()));
    }

    double wallSeconds(int choice) const {
        return manifest.events.wallSeconds[(choice - 1) % manifest.events.wallSeconds.size()];
    }

    const std::vector<Instant>& instants;
    Difficulty difficulty;
    int songFrames;
    ExtraSwitches switches;
    const Manifest& manifest;
    EventGraphs& graphs;
    std::array<HandNotes, 2> handNotes;
    ExtraRules rules;
    MomentWalk walk;
};

// The model wishes freely, so that it remembers a show like those it learned from; the director fits the wishes in.
std::vector<LightEvent> directedShow(LightDirector& director, const SongEvents& events, const Manifest& manifest, EventGraphs& graphs,
                                     const CancellationToken& cancellation, unsigned seed) {
    const std::vector<int> frames = director.momentsAmong(events.peaks, manifest.lights.threshold);
    MomentWalk walk(manifest.lights, graphs, seed);
    for (std::size_t index = 0; index < frames.size(); index++) {
        cancellation.throwIfCancelled();
        std::vector<LightEvent> wishes;
        walk.choose(
            contextAt(events.windows, frames[index], manifest.windows), momentGaps(frames, index), ChartInput{},
            [](int, int) { return true; },
            [&](int slot, int choice) { wishes.push_back(lightEvent(frames[index], slot, choice, manifest.events.laserSpeeds)); });
        director.direct(frames[index], std::move(wishes));
    }
    return director.finish();
}

}

std::vector<LightEvent> lightSong(SongMemory& memory, int songFrames, const SongPlan& plan, const Manifest& manifest, EventGraphs& graphs,
                                  const CancellationToken& cancellation, unsigned seed) {
    EventSpec spec = manifest.lights;
    spec.threshold *= lowestSureness;
    const SongEvents events = readSong(memory, songFrames, manifest, spec, graphs, [](int) { return ChartInput{}; }, cancellation);
    LightDirector director(plan, manifest.audio.framesPerSecond, seed);
    return directedShow(director, events, manifest, graphs, cancellation, seed);
}

ChartExtras addExtras(const std::vector<Instant>& instants, Difficulty difficulty, SongMemory& memory, int songFrames,
                      const ExtraSwitches& switches, const ExtraAmounts& amounts, const Manifest& manifest, EventGraphs& graphs,
                      const CancellationToken& cancellation, unsigned seed) {
    return ExtrasWriter(instants, difficulty, songFrames, switches, amounts, manifest, graphs, seed).run(memory, cancellation);
}

}
