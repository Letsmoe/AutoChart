#pragma once

#include "autochart/light_show.hpp"
#include "autochart/onset_selection.hpp"
#include "autochart/song_plan.hpp"

#include <array>
#include <optional>
#include <random>
#include <vector>

namespace autochart {

// Without the back lights, which fade slowly on their own, see background_glow.hpp.
inline constexpr int drivenGroupCount = lightGroupCount - 1;

// What a part of the song allows its lights.
struct PartLook {
    // The first groupCount of these groups may light up, the first ones when the part starts.
    std::array<int, drivenGroupCount> groups{};
    int groupCount = drivenGroupCount;
    // Of these groups, in one moment.
    int maxChanges = 1;
    int maxLit = drivenGroupCount;
    double brightness = 1;
    int maxLaserSpeed = 0;
    LightColor mainColor = LightColor::Red;
    bool usesBothColors = false;
    bool flashes = false;
    bool movesRings = false;
    // How sure the model has to be of a moment, as a share of its own threshold.
    double sureness = 1;
};

// No look asks for less.
inline constexpr float lowestSureness = 0.5f;

// Progress runs from 0 to 1 through the part.
PartLook partLook(const SongPart& part, double progress);

LightColor otherColor(LightColor color);

// Whether the background has to be dark before a part: for a drop, or because the colour pair changes.
bool goesDarkBefore(const SongPlan& plan, std::size_t part);

// Where the lights go out before a part of the song.
int darkFrom(const SongPlan& plan, std::size_t part, int framesPerSecond);

// Turns the model's wishes, moment by moment, into a light show that follows the song's plan.
class LightDirector {
public:
    // The plan must outlive the director.
    LightDirector(const SongPlan& plan, int framesPerSecond, unsigned seed);

    // The moments the plan leaves to the model, in time order.
    std::vector<int> momentsAmong(const std::vector<OnsetPeak>& peaks, double threshold) const;

    // Adds what the model wants at a moment, changed into what the part allows. Call it in time order.
    void direct(int frame, std::vector<LightEvent> wishes);

    // The whole show. It keeps the flash limit.
    std::vector<LightEvent> finish();

private:
    struct GroupState {
        int value = lightsOff;
        int sinceFrame = 0;
    };

    const SongPart& partAt(int frame) const;
    PartLook lookAt(int frame) const;
    bool belongsToCue(int frame) const;
    void enterPartsUntil(int frame);
    void enterPart(std::size_t index);
    void lightEntrance(const SongPart& part, const PartLook& look);
    void fulfil(const LightEvent& wish);
    void changeLight(const LightEvent& wish);
    void moveRings(const LightEvent& wish);
    void turnLasers(const LightEvent& wish);
    std::optional<int> groupFor(int wishedGroup) const;
    int valueFor(int wishedValue, int group) const;
    // Whether the part has the group and this moment has not changed it yet.
    bool isFree(int group) const;
    // Unless the flash limit forbids it.
    void write(const LightEvent& event);
    void switchOff(int group, int frame);
    bool isLit(int group, int frame) const;
    void thinOut();

    const SongPlan& plan;
    int framesPerSecond;
    std::mt19937 random;
    FlashGuard flashGuard;

    std::vector<LightEvent> lights;
    std::array<GroupState, lightGroupCount> groups;
    std::array<int, 2> laserSpeeds{-1, -1};
    int lastRingFrame;
    bool hasPeakColors = false;
    std::size_t enteredParts = 0;

    int momentFrame = 0;
    PartLook momentLook;
    std::vector<int> changedGroups;
};

}
