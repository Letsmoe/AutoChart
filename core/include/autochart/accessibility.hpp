#pragma once

#include "autochart/chart.hpp"

#include <optional>
#include <string>
#include <vector>

// Changes a level's objects so that it can be played with one hand, sitting or without crouching. Times are
// never changed: an object stays where it is in the music or goes away.
namespace autochart {

struct AccessibleOptions {
    // The hand that plays all notes; both play if it is missing.
    std::optional<Hand> oneHand;
    bool isSeated = false;
    bool isWithoutCrouching = false;

    bool any() const;
    bool changesNotes() const;
    bool operator==(const AccessibleOptions&) const = default;
};

// As in "left seated standing".
std::string optionsText(const AccessibleOptions& options);

// Reads what optionsText wrote.
AccessibleOptions optionsNamed(const std::string& text);

struct PlayNote {
    double seconds = 0;
    double beat = 0;
    Hand hand = Hand::Left;
    Note note;
};

// An arc or a chain. The tail of a chain is its last cell.
struct PlaySlider {
    bool isChain = false;
    Hand hand = Hand::Left;
    double headSeconds = 0;
    double tailSeconds = 0;
    Note head;
    Note tail;
};

struct PlayBomb {
    double seconds = 0;
    int column = 0;
    int row = 0;
};

struct PlayWall {
    double seconds = 0;
    double duration = 0;
    int column = 0;
    int row = 0;
    int width = 1;
    int height = 1;
};

struct LevelObjects {
    std::vector<PlayNote> notes;
    std::vector<PlaySlider> sliders;
    std::vector<PlayBomb> bombs;
    std::vector<PlayWall> walls;
};

struct AdaptedNote {
    Hand hand = Hand::Left;
    Note note;
    bool isArcHead = false;
    bool isArcTail = false;
    bool isChainHead = false;
    // How many notes lie below it in its column at the same time.
    int jumpLayer = 0;
    // To the same hand's neighbouring notes; 0 if there is none.
    double secondsSinceLast = 0;
    double secondsToNext = 0;
};

struct AdaptedSlider {
    Hand hand = Hand::Left;
    Note head;
    Note tail;
};

// In the order of the level's objects. Missing and false ones are taken out of the level.
struct AdaptedLevel {
    std::vector<std::optional<AdaptedNote>> notes;
    std::vector<std::optional<AdaptedSlider>> sliders;
    std::vector<bool> bombs;
    std::vector<bool> walls;
};

AdaptedLevel adaptLevel(const LevelObjects& level, const AccessibleOptions& options, Difficulty difficulty);

}
