#include "autochart/song_plan.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <optional>

namespace autochart {
namespace {

constexpr int bandGroupCount = 16;
constexpr double blockSeconds = 0.5;
// A change is what differs between these many blocks before and after a moment.
constexpr int contextBlocks = 10;
constexpr int minContextBlocks = 4;
constexpr int minPartBlocks = 12;
// In natural log units of the mel levels; a change also has to stand out from the song's usual ones.
constexpr double minChange = 0.3;
constexpr double usualChanges = 1.6;
constexpr double alikeWithin = 0.4;

// Where exactly a part starts: the sharpest step within the reach, seen over the span on both sides.
constexpr double stepReachSeconds = 1.5;
constexpr double stepSpanSeconds = 0.3;

constexpr double quietShare = 0.1;
constexpr double loudShare = 0.95;
// Songs that hardly change in level are not stretched to the full range.
constexpr double minLevelRange = 1.5;

constexpr double quietBelow = 0.45;
constexpr double peakFrom = 0.7;
constexpr double dropRise = 0.18;
// After so large a rise a part need not be among the loudest to be a peak.
constexpr double largeRise = 0.4;
constexpr double peakAfterLargeRise = 0.6;
constexpr double buildUpSeconds = 8;
constexpr double minSecondsBeforeBuildUp = 6;

constexpr double attackRise = 0.35;
constexpr int attackFrames = 3;
constexpr int minAttackGapFrames = 10;

// Mean level of neighbouring bands.
using Sound = std::array<double, bandGroupCount>;

double meanOf(const Sound& sound) {
    double sum = 0;
    for (double level : sound) {
        sum += level;
    }
    return sum / sound.size();
}

double distance(const Sound& first, const Sound& second) {
    double sum = 0;
    for (std::size_t group = 0; group < first.size(); group++) {
        sum += std::pow(first[group] - second[group], 2);
    }
    return std::sqrt(sum / first.size());
}

double valueAtShare(std::vector<double> values, double share) {
    std::sort(values.begin(), values.end());
    return values[static_cast<std::size_t>(share * (values.size() - 1))];
}

Sound soundAt(const MusicFrames& music, int frame) {
    const auto bands = music.values.subspan(static_cast<std::size_t>(frame) * music.framePitch, music.bandCount);
    Sound sound{};
    std::array<int, bandGroupCount> counts{};
    for (int band = 0; band < music.bandCount; band++) {
        const int group = band * bandGroupCount / music.bandCount;
        sound[group] += bands[band];
        counts[group]++;
    }
    for (std::size_t group = 0; group < sound.size(); group++) {
        sound[group] /= std::max(1, counts[group]);
    }
    return sound;
}

Sound averageSound(std::span<const Sound> sounds) {
    Sound average{};
    for (const Sound& sound : sounds) {
        for (std::size_t group = 0; group < average.size(); group++) {
            average[group] += sound[group] / sounds.size();
        }
    }
    return average;
}

// Everything the plan is made from: the sound of every frame and of every block, and how full it is.
class SongSound {
public:
    explicit SongSound(const MusicFrames& music)
        : framesPerSecond(music.framesPerSecond), blockFrames(static_cast<int>(blockSeconds * music.framesPerSecond)) {
        for (int frame = 0; frame < music.frameCount(); frame++) {
            frames.push_back(soundAt(music, frame));
            sumsBefore.push_back(sumsBefore.back() + meanOf(frames.back()));
        }
        for (int first = 0; first < frameCount(); first += blockFrames) {
            blocks.push_back(averageSound(framesBetween(first, first + blockFrames)));
            blockLevels.push_back(meanOf(blocks.back()));
        }
        loud = valueAtShare(blockLevels, loudShare);
        quiet = std::min(valueAtShare(blockLevels, quietShare), loud - minLevelRange);
    }

    int frameCount() const {
        return static_cast<int>(frames.size());
    }

    std::span<const Sound> framesBetween(int first, int end) const {
        return std::span(frames).subspan(first, std::min(end, frameCount()) - first);
    }

    double level(int first, int end) const {
        return (sumsBefore[end] - sumsBefore[first]) / std::max(1, end - first);
    }

    double intensity(int first, int end) const {
        return std::clamp((level(first, end) - quiet) / (loud - quiet), 0.0, 1.0);
    }

    double levelRange() const {
        return loud - valueAtShare(blockLevels, quietShare);
    }

    int framesPerSecond;
    int blockFrames;
    std::vector<Sound> frames;
    std::vector<Sound> blocks;

private:
    // One more than there are frames.
    std::vector<double> sumsBefore{0};
    std::vector<double> blockLevels;
    double loud = 0;
    double quiet = 0;
};

// How different the sound is before and after each block's start.
std::vector<double> changesOf(const std::vector<Sound>& blocks) {
    const int count = static_cast<int>(blocks.size());
    std::vector<double> changes(count, 0);
    for (int index = minContextBlocks; index + minContextBlocks <= count; index++) {
        const int before = std::min(contextBlocks, index);
        const int after = std::min(contextBlocks, count - index);
        changes[index] = distance(averageSound(std::span(blocks).subspan(index - before, before)),
                                  averageSound(std::span(blocks).subspan(index, after)));
    }
    return changes;
}

bool isFarFrom(const std::vector<int>& others, int block) {
    return std::all_of(others.begin(), others.end(), [&](int other) { return std::abs(block - other) >= minPartBlocks; });
}

// The strongest changes first, as long as they leave parts of a useful length.
std::vector<int> changingBlocks(const std::vector<Sound>& blocks) {
    const std::vector<double> changes = changesOf(blocks);
    const double threshold = std::max(minChange, usualChanges * valueAtShare(changes, 0.5));
    std::vector<int> candidates;
    for (int block = 0; block < static_cast<int>(changes.size()); block++) {
        if (changes[block] >= threshold) {
            candidates.push_back(block);
        }
    }
    std::stable_sort(candidates.begin(), candidates.end(), [&](int first, int second) { return changes[first] > changes[second]; });

    std::vector<int> taken{0, static_cast<int>(blocks.size())};
    for (int block : candidates) {
        if (isFarFrom(taken, block)) {
            taken.push_back(block);
        }
    }
    std::sort(taken.begin(), taken.end());
    return {taken.begin() + 1, taken.end() - 1};
}

int sharpestStep(const SongSound& song, int around) {
    const int reach = static_cast<int>(stepReachSeconds * song.framesPerSecond);
    const int span = static_cast<int>(stepSpanSeconds * song.framesPerSecond);
    int sharpest = around;
    double largest = 0;
    for (int frame = std::max(span, around - reach); frame <= std::min(song.frameCount() - span, around + reach); frame++) {
        const double step = std::abs(song.level(frame, frame + span) - song.level(frame - span, frame));
        if (step > largest) {
            sharpest = frame;
            largest = step;
        }
    }
    return sharpest;
}

std::vector<SongPart> partsOf(const SongSound& song) {
    std::vector<int> starts{0};
    for (int block : changingBlocks(song.blocks)) {
        starts.push_back(sharpestStep(song, block * song.blockFrames));
    }
    starts.push_back(song.frameCount());

    std::vector<SongPart> parts;
    for (std::size_t index = 0; index + 1 < starts.size(); index++) {
        parts.push_back(SongPart{
            .firstFrame = starts[index], .endFrame = starts[index + 1], .intensity = song.intensity(starts[index], starts[index + 1])});
    }
    return parts;
}

// The intensity that half of the song stays below.
double middleIntensity(std::vector<SongPart> parts) {
    std::sort(parts.begin(), parts.end(), [](const SongPart& first, const SongPart& second) { return first.intensity < second.intensity; });
    int remaining = 0;
    for (const SongPart& part : parts) {
        remaining += part.endFrame - part.firstFrame;
    }
    remaining /= 2;
    for (const SongPart& part : parts) {
        remaining -= part.endFrame - part.firstFrame;
        if (remaining <= 0) {
            return part.intensity;
        }
    }
    return 1;
}

PartKind kindFor(double intensity, double rise, double peakIntensity) {
    if (intensity < quietBelow) {
        return PartKind::Quiet;
    }
    if (intensity >= peakIntensity || (rise >= largeRise && intensity >= peakAfterLargeRise)) {
        return PartKind::Peak;
    }
    return PartKind::Steady;
}

void nameKinds(std::vector<SongPart>& parts) {
    const double peakIntensity = std::max(peakFrom, middleIntensity(parts));
    double previousIntensity = 1;
    for (SongPart& part : parts) {
        const double rise = part.intensity - previousIntensity;
        part.kind = kindFor(part.intensity, rise, peakIntensity);
        part.startsWithDrop = part.kind == PartKind::Peak && rise >= dropRise;
        previousIntensity = part.intensity;
    }
    // Without any contrast nothing stands out.
    if (parts.size() == 1) {
        parts.front().kind = PartKind::Steady;
    }
}

// The last seconds before every drop, or all of a short part, lead up to it.
std::vector<SongPart> withBuildUps(const std::vector<SongPart>& parts, int framesPerSecond) {
    const int buildUpFrames = static_cast<int>(buildUpSeconds * framesPerSecond);
    const int minFramesBefore = static_cast<int>(minSecondsBeforeBuildUp * framesPerSecond);
    std::vector<SongPart> result;
    for (std::size_t index = 0; index < parts.size(); index++) {
        SongPart part = parts[index];
        const bool leadsToDrop = index + 1 < parts.size() && parts[index + 1].startsWithDrop;
        const bool hasRoom = part.endFrame - part.firstFrame >= buildUpFrames + minFramesBefore;
        if (leadsToDrop && hasRoom) {
            SongPart before = part;
            before.endFrame = part.endFrame - buildUpFrames;
            part.firstFrame = before.endFrame;
            part.startsWithDrop = false;
            result.push_back(before);
        }
        if (leadsToDrop) {
            part.kind = PartKind::BuildUp;
        }
        result.push_back(part);
    }
    return result;
}

// Music changes most where bars begin.
int findFirstBarBeat(const SongSound& song, const std::vector<int>& beats) {
    std::array<double, beatsPerBar> changes{};
    std::array<int, beatsPerBar> counts{};
    for (std::size_t beat = 1; beat + 1 < beats.size(); beat++) {
        const Sound before = averageSound(song.framesBetween(beats[beat - 1], beats[beat]));
        const Sound after = averageSound(song.framesBetween(beats[beat], beats[beat + 1]));
        changes[beat % beatsPerBar] += distance(before, after);
        counts[beat % beatsPerBar]++;
    }
    for (std::size_t place = 0; place < changes.size(); place++) {
        changes[place] /= std::max(1, counts[place]);
    }
    return static_cast<int>(std::max_element(changes.begin(), changes.end()) - changes.begin());
}

// Moves the borders between parts to the nearest starts of bars.
void alignToBars(std::vector<SongPart>& parts, const std::vector<int>& barStarts) {
    for (std::size_t index = 1; index < parts.size(); index++) {
        const int start = parts[index].firstFrame;
        const int nearest = *std::min_element(barStarts.begin(), barStarts.end(),
                                              [&](int first, int second) { return std::abs(first - start) < std::abs(second - start); });
        if (nearest > parts[index - 1].firstFrame && nearest < parts[index].endFrame) {
            parts[index].firstFrame = nearest;
            parts[index - 1].endFrame = nearest;
        }
    }
}

std::vector<int> everyBar(const std::vector<int>& beats, int firstBarBeat) {
    std::vector<int> barStarts;
    for (std::size_t beat = firstBarBeat; beat < beats.size(); beat += beatsPerBar) {
        barStarts.push_back(beats[beat]);
    }
    return barStarts;
}

// The most similar of the known sounds, if one is similar enough.
std::optional<int> alikeSound(const std::vector<Sound>& known, const Sound& sound) {
    std::optional<int> nearest;
    double nearestDistance = alikeWithin;
    for (std::size_t index = 0; index < known.size(); index++) {
        const double difference = distance(known[index], sound);
        if (difference < nearestDistance) {
            nearest = static_cast<int>(index);
            nearestDistance = difference;
        }
    }
    return nearest;
}

void nameLooks(std::vector<SongPart>& parts, const SongSound& song) {
    std::map<PartKind, std::vector<Sound>> soundsByKind;
    for (SongPart& part : parts) {
        const Sound sound = averageSound(song.framesBetween(part.firstFrame, part.endFrame));
        std::vector<Sound>& known = soundsByKind[part.kind];
        const std::optional<int> alike = alikeSound(known, sound);
        part.look = alike.value_or(static_cast<int>(known.size()));
        if (!alike) {
            known.push_back(sound);
        }
    }
}

double attacksPerSecond(const SongSound& song) {
    int attacks = 0;
    int latest = -minAttackGapFrames;
    for (int frame = attackFrames; frame + attackFrames <= song.frameCount(); frame++) {
        const double rise = song.level(frame, frame + attackFrames) - song.level(frame - attackFrames, frame);
        if (rise >= attackRise && frame - latest >= minAttackGapFrames) {
            attacks++;
            latest = frame;
        }
    }
    return static_cast<double>(attacks) * song.framesPerSecond / song.frameCount();
}

double brightnessOf(const SongSound& song) {
    const Sound average = averageSound(song.blocks);
    double difference = 0;
    for (std::size_t group = 0; group < average.size() / 2; group++) {
        difference += average[average.size() - 1 - group] - average[group];
    }
    return difference / (average.size() / 2.0);
}

}

std::string_view partKindName(PartKind kind) {
    constexpr std::array<std::string_view, 4> names{"Quiet", "Steady", "BuildUp", "Peak"};
    return names[static_cast<std::size_t>(kind)];
}

SongPlan planSong(const MusicFrames& music, const std::vector<int>& beats) {
    if (music.values.empty()) {
        return SongPlan{};
    }
    const SongSound song(music);
    std::vector<SongPart> parts = partsOf(song);
    nameKinds(parts);
    parts = withBuildUps(parts, music.framesPerSecond);
    int firstBarBeat = 0;
    if (beats.size() > beatsPerBar) {
        firstBarBeat = findFirstBarBeat(song, beats);
        alignToBars(parts, everyBar(beats, firstBarBeat));
    }
    nameLooks(parts, song);
    return SongPlan{std::move(parts),
                    SongCharacter{.pace = attacksPerSecond(song), .brightness = brightnessOf(song), .contrast = song.levelRange()},
                    firstBarBeat};
}

}
