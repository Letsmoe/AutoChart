#pragma once

#include "autochart/chart.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace autochart {

// Joins a note with the same hand's next one; the saber follows it. Both are indexes of instants.
struct Arc {
    Hand hand = Hand::Left;
    std::size_t head = 0;
    std::size_t tail = 0;

    bool operator==(const Arc&) const = default;
};

// Stretches a note over the next cells along its cut.
struct Chain {
    Hand hand = Hand::Left;
    std::size_t instant = 0;
    int cells = 1;

    bool operator==(const Chain&) const = default;
};

struct Bomb {
    int frame = 0;
    int column = 0;
    int row = 0;

    bool operator==(const Bomb&) const = default;
};

struct Wall {
    int frame = 0;
    double seconds = 0;
    int column = 0;
    int row = 0;
    int width = 1;
    int height = 1;

    bool operator==(const Wall&) const = default;
};

// An event of the game's classic stages, with the game's numbers for type and value.
struct LightEvent {
    int frame = 0;
    int type = 0;
    int value = 0;
    // Of a light group; 1 is the stage's own.
    double brightness = 1;

    bool operator==(const LightEvent&) const = default;
};

struct ChartExtras {
    std::vector<Arc> arcs;
    std::vector<Chain> chains;
    std::vector<Bomb> bombs;
    std::vector<Wall> walls;
};

// What levels hold besides notes.
struct ExtraSwitches {
    bool arcs = true;
    bool chains = true;
    bool bombs = true;
    bool walls = true;
    bool lights = true;

    bool operator==(const ExtraSwitches&) const = default;
};

// How much of an extra a level holds, from -1 for hardly any to 1 for many. 0 leaves it to the model.
struct ExtraAmounts {
    double arcs = 0;
    double chains = 0;
};

// What both leave on.
ExtraSwitches bothOn(const ExtraSwitches& first, const ExtraSwitches& second);

// The names of what is switched off, as in "chains walls". Empty when everything is on.
std::string switchedOff(const ExtraSwitches& switches);

// Reads what switchedOff wrote.
ExtraSwitches switchesWithout(const std::string& names);

}
