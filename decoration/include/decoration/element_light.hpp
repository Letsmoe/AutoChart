#pragma once

#include "decoration/element_placement.hpp"

namespace autochart {

// Red, green and blue; 1 is full brightness.
using Rgb = Triple;

struct LampGroup {
    int id = 0;
    std::vector<Rgb> lamps;
};

// What the lights of the stage show at a moment.
struct StageLights {
    // By the type of the basic event. Empty for a type the stage has no lights for.
    std::array<std::optional<Rgb>, 5> events;
    // The ones that have colours, by rising id.
    std::vector<LampGroup> groups;
    // The colours of the moment: the boost colours while the level uses them.
    Rgb left{1, 1, 1};
    Rgb right{1, 1, 1};
    Rgb white{1, 1, 1};
    Rgb leftBoost{1, 1, 1};
    Rgb rightBoost{1, 1, 1};
};

struct SongMoment {
    double beat = 0;
    double beatsPerMinute = 120;
};

// Effects that run along a shape. The others are part of the colour.
enum class ShapeEffect : std::uint8_t { None, Sweep, Flow };

// The light a channel follows.
struct DrivenLight {
    Rgb rgb{1, 1, 1};
    // Of the colours that are not the light's own.
    float strength = 1;
};

// The part behind the decimal point, also of negative numbers from 0 to 1.
double fraction(double value);

// isSwapped takes the light on the other side of the lane.
DrivenLight drivenLight(const Channel& channel, const StageLights& lights, int copy, bool isSwapped);

// The colour as it is at the moment, with left and right swapped if wanted.
Rgb mixedColor(const ColorMix& mix, const DrivenLight& driven, const StageLights& lights, bool isSwapped);

// Where in its run the channel's effect is, from 0 to 1.
float runOf(const Channel& channel, const SongMoment& moment);

// The brightness of a whole copy by the channel's effect, from 0 to 1.
float copyLevel(EffectType effect, float run, const CopyPlace& copy);

ShapeEffect shapeEffectOf(EffectType effect);

// The brightness at a place along the shape, from 0 to 1. phase and run count from 0 to 1.
float shapeLevel(ShapeEffect effect, float run, float phase);

}
