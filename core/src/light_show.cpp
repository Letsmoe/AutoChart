#include "autochart/light_show.hpp"

#include <algorithm>

namespace autochart {
namespace {

// Jumps this close together are seen as one flash.
constexpr double sameFlashSeconds = 0.1;
// How much of the stage each group lights; the back lights colour the air everywhere.
constexpr std::array<int, lightGroupCount> groupWeights{3, 1, 1, 1, 1};
constexpr int stageFlashWeight = 3;
constexpr double visibleRise = 0.2;

}

FlashGuard::FlashGuard(const FlashLimit& limit, int framesPerSecond)
    : limit(limit),
      sameFlashFrames(static_cast<int>(sameFlashSeconds * framesPerSecond)),
      watchedFrames(framesPerSecond + sameFlashFrames) {}

bool FlashGuard::permits(const LightEvent& event) const {
    if (!isJump(event)) {
        return true;
    }
    const auto groupJumps = std::count_if(jumps.begin(), jumps.end(),
                                          [&](const Jump& jump) { return jump.group == event.type && isRecent(jump.frame, event.frame); });
    if (groupJumps >= limit.groupFlashes) {
        return false;
    }
    const auto recentFlashes =
        std::count_if(stageFlashes.begin(), stageFlashes.end(), [&](int frame) { return isRecent(frame, event.frame); });
    return recentFlashes < limit.stageFlashes || !startsStageFlash(event);
}

void FlashGuard::record(const LightEvent& event) {
    if (event.type >= lightGroupCount) {
        return;
    }
    if (isJump(event)) {
        std::erase_if(jumps, [&](const Jump& jump) { return !isRecent(jump.frame, event.frame); });
        std::erase_if(stageFlashes, [&](int frame) { return !isRecent(frame, event.frame); });
        if (startsStageFlash(event)) {
            stageFlashes.push_back(event.frame);
        }
        jumps.push_back(Jump{event.frame, event.type});
    }
    groups[event.type] = GroupLight{event.value, event.brightness};
}

// Whether a light becomes visibly brighter or changes its colour. Fading lights count as dark.
bool FlashGuard::isJump(const LightEvent& event) const {
    if (event.type >= lightGroupCount || event.value == lightsOff) {
        return false;
    }
    const GroupLight& light = groups[event.type];
    if (light.value == lightsOff || lightEffect(light.value) == LightEffect::Fade) {
        return true;
    }
    const LightEffect effect = lightEffect(event.value);
    return effect == LightEffect::Flash || effect == LightEffect::Fade || lightColor(event.value) != lightColor(light.value) ||
           event.brightness - light.brightness >= visibleRise;
}

// Whether the event and the jumps just before it light most of the stage, and no flash that just began covers that.
bool FlashGuard::startsStageFlash(const LightEvent& event) const {
    int weight = groupWeights[event.type];
    for (const Jump& jump : jumps) {
        if (jump.frame > event.frame - sameFlashFrames && jump.group != event.type) {
            weight += groupWeights[jump.group];
        }
    }
    const bool isCovered = !stageFlashes.empty() && event.frame - stageFlashes.back() < sameFlashFrames;
    return weight >= stageFlashWeight && !isCovered;
}

}
