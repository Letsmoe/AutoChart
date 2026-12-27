#include "decoration/cue_track.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <ranges>

namespace autochart {
namespace {

// Cues that cut each other off are followed back this far.
constexpr std::size_t mostUnfinished = 4096;
constexpr double degree = std::numbers::pi / 180;
constexpr double leastAngle = 1e-4;
// Closer to straight up or down, the turns around y and z cannot be told apart.
constexpr double steepest = 0.9999999;

using Quaternion = std::array<double, 4>;

Quaternion quaternionOf(const Triple& degrees) {
    const double sinX = std::sin(degrees[0] * degree / 2);
    const double cosX = std::cos(degrees[0] * degree / 2);
    const double sinY = std::sin(degrees[1] * degree / 2);
    const double cosY = std::cos(degrees[1] * degree / 2);
    const double sinZ = std::sin(degrees[2] * degree / 2);
    const double cosZ = std::cos(degrees[2] * degree / 2);
    return {cosY * sinX * cosZ + sinY * cosX * sinZ, sinY * cosX * cosZ - cosY * sinX * sinZ, cosY * cosX * sinZ - sinY * sinX * cosZ,
            cosY * cosX * cosZ + sinY * sinX * sinZ};
}

Triple degreesOf(const Quaternion& turn) {
    const auto [x, y, z, w] = turn;
    const double sine = 2 * (w * x - y * z);
    if (std::abs(sine) > steepest) {
        return {static_cast<float>(std::copysign(90.0, sine)), static_cast<float>(2 * std::atan2(y, w) / degree), 0};
    }
    return {
        static_cast<float>(std::asin(sine) / degree),
        static_cast<float>(std::atan2(2 * (x * z + w * y), 1 - 2 * (x * x + y * y)) / degree),
        static_cast<float>(std::atan2(2 * (x * y + w * z), 1 - 2 * (x * x + z * z)) / degree),
    };
}

// The shortest way from one rotation to another.
Triple turnedShort(const Triple& from, const Triple& to, double share) {
    const Quaternion first = quaternionOf(from);
    const Quaternion second = quaternionOf(to);
    double likeness = 0;
    for (std::size_t index = 0; index < 4; index++) {
        likeness += first[index] * second[index];
    }
    const double angle = std::acos(std::min(1.0, std::abs(likeness)));
    double firstWeight = 1 - share;
    double secondWeight = share;
    if (angle > leastAngle) {
        firstWeight = std::sin((1 - share) * angle) / std::sin(angle);
        secondWeight = std::sin(share * angle) / std::sin(angle);
    }
    secondWeight = std::copysign(1.0, likeness) * secondWeight;
    Quaternion blend;
    for (std::size_t index = 0; index < 4; index++) {
        blend[index] = first[index] * firstWeight + second[index] * secondWeight;
    }
    return degreesOf(blend);
}

template <std::size_t width>
std::array<float, width> blended(const std::array<float, width>& from, const std::array<float, width>& to, double share) {
    const auto part = static_cast<float>(share);
    std::array<float, width> result;
    for (std::size_t index = 0; index < width; index++) {
        result[index] = from[index] + (to[index] - from[index]) * part;
    }
    return result;
}

// The values of a step's points.
template <std::size_t width>
class StepValues {
public:
    using Values = std::array<float, width>;

    StepValues(const CueStep& step, const PathPool& pool, int sharingCopies) : step(step), pool(pool), sharingCopies(sharingCopies) {}

    Values operator[](std::size_t row) const {
        const float* first = pool.values.data() + step.firstValue;
        Values values;
        if constexpr (width == colorWidth) {
            const ChannelColors& colors = pool.colors[static_cast<std::size_t>(first[row])];
            std::copy_n(colors.front().data(), width, values.begin());
        } else {
            std::copy_n(first + row * width, width, values.begin());
        }
        if (sharingCopies > 0) {
            values[0] = stepDegrees(values[0], sharingCopies);
        }
        return values;
    }

    Values between(const Values& from, const Values& to, double share) const {
        if constexpr (width == 3) {
            if (step.turnsShort) {
                return turnedShort(from, to, share);
            }
        }
        return blended(from, to, share);
    }

    // Between the points before and at row, by Catmull and Rom.
    Values onCurve(std::size_t row, double share) const {
        const Values before = (*this)[std::max<std::size_t>(row, 2) - 2];
        const Values from = (*this)[row - 1];
        const Values to = (*this)[row];
        const Values after = (*this)[std::min<std::size_t>(row + 1, step.pointCount - 1)];
        const double square = share * share;
        const double cube = square * share;
        Values result;
        for (std::size_t index = 0; index < width; index++) {
            const double a = before[index];
            const double b = from[index];
            const double c = to[index];
            const double d = after[index];
            const double sum = 2 * b + (c - a) * share + (2 * a - 5 * b + 4 * c - d) * square + (3 * b - a - 3 * c + d) * cube;
            result[index] = static_cast<float>(sum / 2);
        }
        return result;
    }

    Values onPath(double time) const {
        const PathPoint* points = pool.points.data() + step.firstPoint;
        const PathPoint* end = points + step.pointCount;
        const PathPoint* next = std::ranges::upper_bound(points, end, time, {}, &PathPoint::time);
        const auto row = static_cast<std::size_t>(next - points);
        if (row == 0 || next == end) {
            return (*this)[std::min<std::size_t>(row, step.pointCount - 1)];
        }
        const double start = (next - 1)->time;
        const double share = eased(next->easing, (time - start) / (next->time - start));
        if (next->isSpline) {
            return onCurve(row, share);
        }
        return between((*this)[row - 1], (*this)[row], share);
    }

private:
    const CueStep& step;
    const PathPool& pool;
    int sharingCopies;
};

}

float stepDegrees(float degrees, int copies) {
    if (degrees >= 360) {
        return degrees / static_cast<float>(copies);
    }
    return degrees / static_cast<float>(std::max(1, copies - 1));
}

template <std::size_t width>
CueTrack<width>::CueTrack(const std::optional<Values>& rest, std::vector<StepTrain> trains, const Rules& rules)
    : rest(rest), now(rest), trains(std::move(trains)), rules(rules), from(rest) {}

template <std::size_t width>
bool CueTrack<width>::isLater(const Begun& candidate, const Begun& other) {
    if (candidate.start != other.start) {
        return candidate.start > other.start;
    }
    if (!other.step || candidate.rank != other.rank) {
        return !other.step || candidate.rank > other.rank;
    }
    return candidate.step->order > other.step->order;
}

template <std::size_t width>
typename CueTrack<width>::Search CueTrack<width>::find(double beat, const Begun* cutter) const {
    Search search;
    for (const StepTrain& train : trains) {
        const CueStep* end = train.steps + train.count;
        const auto startOf = [&](const CueStep& step) { return step.beat + train.delay; };
        const auto begunAt = [&](const CueStep* step) { return Begun{.step = step, .start = startOf(*step), .rank = train.rank}; };
        const CueStep* later = std::ranges::upper_bound(train.steps, end, beat, {}, startOf);
        if (later != end) {
            search.next = std::min(search.next, startOf(*later));
        }
        while (cutter && later != train.steps && !isLater(*cutter, begunAt(later - 1))) {
            later--;
        }
        if (later != train.steps && isLater(begunAt(later - 1), search.begun)) {
            search.begun = begunAt(later - 1);
        }
    }
    return search;
}

template <std::size_t width>
bool CueTrack<width>::isUnderWay(const Begun& begun, double beat) const {
    return !rules.isInstant && beat - begun.start < begun.step->length * begun.step->runs;
}

template <std::size_t width>
typename CueTrack<width>::Values CueTrack<width>::valueOf(const Begun& begun, double beat, const std::optional<Values>& start,
                                                          const PathPool& pool) const {
    const CueStep& step = *begun.step;
    const StepValues<width> values(step, pool, rules.sharingCopies);
    double time = step.length;
    if (isUnderWay(begun, beat)) {
        const double run = (beat - begun.start) / step.length;
        time = eased(step.easing, run - std::floor(run)) * step.length;
    }
    if (!step.goesFromHere && step.length <= 0) {
        return values[step.pointCount - 1];
    }
    if (!step.goesFromHere) {
        return values.onPath(time);
    }
    if (!start || !isUnderWay(begun, beat)) {
        return values[0];
    }
    return values.between(*start, values[0], time / step.length);
}

// Follows steps that were cut off back to one whose value does not depend on those before it.
template <std::size_t width>
std::optional<typename CueTrack<width>::Values> CueTrack<width>::valueBefore(const Begun& begun, const PathPool& pool) const {
    std::vector<Begun> unfinished{begun};
    std::optional<Values> value = rest;
    while (unfinished.size() < mostUnfinished) {
        const Begun& cutter = unfinished.back();
        const Begun earlier = find(cutter.start, &cutter).begun;
        if (!earlier.step) {
            break;
        }
        if (!earlier.step->goesFromHere || !isUnderWay(earlier, cutter.start) || earlier == running) {
            value = valueOf(earlier, cutter.start, from, pool);
            break;
        }
        unfinished.push_back(earlier);
    }
    for (std::size_t index = unfinished.size() - 1; index > 0; index--) {
        value = valueOf(unfinished[index], unfinished[index - 1].start, value, pool);
    }
    return value;
}

template <std::size_t width>
bool CueTrack<width>::update(double beat, const PathPool& pool) {
    if (beat >= stillStart && beat < stillEnd) {
        return false;
    }
    if (!running.step || beat < running.start || beat >= next) {
        const Search search = find(beat, nullptr);
        if (search.begun.step && search.begun.step->goesFromHere && search.begun != running) {
            from = valueBefore(search.begun, pool);
        }
        running = search.begun;
        next = search.next;
    }
    stillStart = beat;
    stillEnd = next;
    if (!running.step) {
        now = rest;
        return true;
    }
    if (isUnderWay(running, beat)) {
        stillEnd = beat;
    }
    now = valueOf(running, beat, from, pool);
    return true;
}

template class CueTrack<1>;
template class CueTrack<3>;
template class CueTrack<colorWidth>;

}
