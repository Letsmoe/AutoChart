#pragma once

#include "autochart/extras.hpp"

#include <vector>

namespace autochart {

// The lights of the game's newer stages, whose groups consist of single lamps that can be coloured, turned and moved
// one after the other. The numbers are those of the level format.

// Which lamps of a group take part.
struct LampFilter {
    // Sections: the group in partCount equal parts, of which the part-th takes part.
    // Every: each partCount-th lamp, from the part-th on.
    enum class Kind { Sections = 1, Every = 2 };

    Kind kind = Kind::Sections;
    int partCount = 1;
    int part = 0;
};

// How a value or a delay grows from the first lamp to the last: in total, or by each lamp.
struct Spread {
    enum class Kind { Total = 1, PerLamp = 2 };

    double amount = 0;
    Kind kind = Kind::Total;
};

enum class LampColor { First = 0, Second = 1, White = 2 };

struct ColorStep {
    double seconds = 0;
    LampColor color = LampColor::First;
    double brightness = 1;
    // Fades from the step before instead of switching.
    bool fades = false;
};

enum class Easing { Jump = -1, Linear = 0, EaseIn = 1, EaseOut = 2, EaseInOut = 3, SinkBack = 22, SnapIn = 23 };
enum class Axis { X = 0, Y = 1, Z = 2 };
enum class TurnDirection { Shortest = 0, Clockwise = 1, Counterclockwise = 2 };

// The easing leads here from the step before.
struct TurnStep {
    double seconds = 0;
    double degrees = 0;
    Easing easing = Easing::Jump;
    TurnDirection direction = TurnDirection::Shortest;
    int extraTurns = 0;
};

struct MoveStep {
    double seconds = 0;
    double distance = 0;
    Easing easing = Easing::Jump;
};

struct ColorBox {
    LampFilter lamps;
    // In seconds.
    Spread delay;
    std::vector<ColorStep> steps;
};

struct TurnBox {
    LampFilter lamps;
    Spread delay;
    Spread degrees;
    Axis axis = Axis::X;
    std::vector<TurnStep> steps;
};

struct MoveBox {
    LampFilter lamps;
    Spread delay;
    Spread distance;
    Axis axis = Axis::X;
    std::vector<MoveStep> steps;
};

template <typename Box>
struct GroupEvent {
    int frame = 0;
    int group = 0;
    std::vector<Box> boxes;
};

struct GroupLights {
    // The lights without lamps of their own.
    std::vector<LightEvent> events;
    std::vector<GroupEvent<ColorBox>> colors;
    std::vector<GroupEvent<TurnBox>> turns;
    std::vector<GroupEvent<MoveBox>> moves;
};

}
