#pragma once

#include "autochart/extras.hpp"

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace autochart {

// The game's numbers for the types of light events. Types 0 to 4 are the light groups.
enum LightEventType {
    BackLights = 0,
    RingLights = 1,
    LeftLasers = 2,
    RightLasers = 3,
    CentreLights = 4,
    // Value 1 changes the lights to the stage's second pair of colours, 0 back.
    PeakColors = 5,
    RingSpin = 8,
    RingZoom = 9,
    LeftLaserSpeed = 12,
    RightLaserSpeed = 13,
};

inline constexpr int lightGroupCount = 5;

enum class LightColor { Blue, Red, White };
enum class LightEffect { On, Flash, Fade, Transition };

constexpr int lightsOff = 0;

// The game's value of a light group's event.
constexpr int lightValue(LightColor color, LightEffect effect) {
    return 1 + 4 * static_cast<int>(color) + static_cast<int>(effect);
}

// Of any value but lightsOff.
constexpr LightColor lightColor(int value) {
    return static_cast<LightColor>((value - 1) / 4);
}

constexpr LightEffect lightEffect(int value) {
    return static_cast<LightEffect>((value - 1) % 4);
}

// How often lights may jump up or change colour in any one second. Fast flashes are unpleasant in VR and can
// cause seizures; the usual advice is at most three a second.
struct FlashLimit {
    // Of most of the stage at once: the back lights, or three other groups.
    int stageFlashes = 0;
    // Of a single group.
    int groupFlashes = 0;
};

inline constexpr FlashLimit flashLimit{.stageFlashes = 2, .groupFlashes = 3};

// Watches a light show in time order and tells which events the limit still permits. Changes of the colour pair
// are not counted; all lights have to be off at them.
class FlashGuard {
public:
    FlashGuard(const FlashLimit& limit, int framesPerSecond);

    bool permits(const LightEvent& event) const;
    void record(const LightEvent& event);

private:
    struct GroupLight {
        int value = lightsOff;
        double brightness = 0;
    };

    struct Jump {
        int frame;
        int group;
    };

    bool isJump(const LightEvent& event) const;
    bool startsStageFlash(const LightEvent& event) const;
    bool isRecent(int frame, int now) const {
        return frame > now - watchedFrames;
    }

    FlashLimit limit;
    int sameFlashFrames;
    // A little over a second: where in its first moments a flash is seen to begin does not matter then.
    int watchedFrames;
    std::array<GroupLight, lightGroupCount> groups;
    std::vector<Jump> jumps;
    // Where each began.
    std::vector<int> stageFlashes;
};

}
