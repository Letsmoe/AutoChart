#pragma once

#include "decoration/affine.hpp"
#include "decoration/easing.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

// How cues move a value through the song. The site computes the same; its docs/elements.md describes the rules.
namespace autochart {

// The most colour channels a shape has.
inline constexpr std::size_t maxChannels = 3;

// The colours of the moment that a colour can stand for. Light is that of the light a channel follows.
enum class NamedColor { Light, Left, Right, White, LeftBoost, RightBoost };
inline constexpr std::size_t namedColorCount = 6;

// Red, green and blue of its own, then its share of each of the named colours, whose own colours may change at any
// time. All of it can be blended number by number.
using ColorMix = std::array<float, 3 + namedColorCount>;
using ChannelColors = std::array<ColorMix, maxChannels>;

inline constexpr std::size_t colorWidth = maxChannels * (3 + namedColorCount);

struct PathPoint {
    // Beats since the cue began.
    double time = 0;
    // For the way to this point.
    Easing easing;
    bool isSpline = false;
};

// The points of all paths of a show.
struct PathPool {
    std::vector<PathPoint> points;
    // As many for each point as its field has numbers. A colour is an index into colors.
    std::vector<float> values;
    std::vector<ChannelColors> colors;
};

// What a cue does to one field.
struct CueStep {
    double beat = 0;
    // Of one run.
    double length = 0;
    double runs = 1;
    std::size_t firstPoint = 0;
    std::size_t firstValue = 0;
    std::uint32_t pointCount = 1;
    // Its cue's place in the list. Of cues that begin at the same time, the last one counts.
    std::uint32_t order = 0;
    Easing easing;
    // Has a value instead of a path, so it goes there from wherever the field is.
    bool goesFromHere = true;
    bool turnsShort = false;
};

// Steps that begin in the order of their beats, all of them later by the same delay.
struct StepTrain {
    const CueStep* steps = nullptr;
    std::size_t count = 0;
    double delay = 0;
    // Of steps that begin at the same time, the one of the train with the highest rank counts.
    std::size_t rank = 0;
};

// The step from one copy to the next around a part of a circle. A full one does not repeat its start.
float stepDegrees(float degrees, int copies);

// One field of one thing over the song. width is how many numbers it has.
template <std::size_t width>
class CueTrack {
public:
    using Values = std::array<float, width>;

    struct Rules {
        // Every cue is at its end when it begins.
        bool isInstant = false;
        // Values are degrees that this many copies share; the track has the step from one to the next. 0 for others.
        int sharingCopies = 0;
    };

    // A field without a rest has no value before its first cue.
    CueTrack(const std::optional<Values>& rest, std::vector<StepTrain> trains, const Rules& rules);

    // Goes to a beat, before or after the last one. Returns whether the value may have changed.
    bool update(double beat, const PathPool& pool);

    const std::optional<Values>& value() const {
        return now;
    }
    // At any beat from stillFrom() on and before stillUntil(), the value is the same.
    double stillFrom() const {
        return stillStart;
    }
    double stillUntil() const {
        return stillEnd;
    }

private:
    static constexpr double never = std::numeric_limits<double>::infinity();

    // A step that has begun, by its own delay.
    struct Begun {
        const CueStep* step = nullptr;
        double start = -never;
        std::size_t rank = 0;

        bool operator==(const Begun&) const = default;
    };

    struct Search {
        Begun begun;
        // When another step takes over.
        double next = never;
    };

    // Of the steps that begin right at the beat, only those that another one cuts off, if there is one.
    Search find(double beat, const Begun* cutter) const;
    static bool isLater(const Begun& candidate, const Begun& other);
    bool isUnderWay(const Begun& begun, double beat) const;
    std::optional<Values> valueBefore(const Begun& begun, const PathPool& pool) const;
    Values valueOf(const Begun& begun, double beat, const std::optional<Values>& start, const PathPool& pool) const;

    std::optional<Values> rest;
    std::optional<Values> now;
    std::vector<StepTrain> trains;
    Rules rules;
    Begun running;
    // What the running step started from, if it goes from there.
    std::optional<Values> from;
    double next = -never;
    double stillStart = never;
    double stillEnd = -never;
};

extern template class CueTrack<1>;
extern template class CueTrack<3>;
extern template class CueTrack<colorWidth>;

}
