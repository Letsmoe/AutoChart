#include "stage_reader.hpp"

#include "main.hpp"

#include "GlobalNamespace/BasicBeatmapEventType.hpp"
#include "GlobalNamespace/TrackLaneRing.hpp"
#include "UnityEngine/FindObjectsSortMode.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/Transform.hpp"

#include <algorithm>

namespace autochart {
namespace {

template <typename Component>
std::vector<UnityW<Component>> allOf() {
    std::vector<UnityW<Component>> components;
    for (Component* component : UnityEngine::Object::FindObjectsByType<Component*>(UnityEngine::FindObjectsSortMode::None)) {
        components.emplace_back(component);
    }
    return components;
}

template <typename Component>
UnityW<Component> anyOf() {
    const std::vector<UnityW<Component>> components = allOf<Component>();
    if (components.empty()) {
        return nullptr;
    }
    return components.front();
}

Rgb rgbOf(const UnityEngine::Color& color) {
    return {color.r, color.g, color.b};
}

// The game keeps the brightness of a light in the alpha value of its colour.
Rgb lightOf(const UnityEngine::Color& color) {
    return {color.r * color.a, color.g * color.a, color.b * color.a};
}

float distanceOf(UnityW<GlobalNamespace::LightPairRotationEventEffect> laser) {
    return laser->get_transform()->get_position().z;
}

float angleOf(GlobalNamespace::LightPairRotationEventEffect_RotationData* rotation) {
    if (!rotation) {
        return 0;
    }
    return rotation->rotationAngle;
}

}

StageReader::StageReader(GlobalNamespace::ColorScheme* colors)
    : manager(anyOf<GlobalNamespace::LightWithIdManager>()),
      rings(anyOf<GlobalNamespace::TrackLaneRingsManager>()),
      lasers(allOf<GlobalNamespace::LightPairRotationEventEffect>()) {
    usualColors.left = rgbOf(colors->environmentColor0);
    usualColors.right = rgbOf(colors->environmentColor1);
    usualColors.white = rgbOf(colors->environmentColorW);
    usualColors.leftBoost = usualColors.left;
    usualColors.rightBoost = usualColors.right;
    if (colors->supportsEnvironmentColorBoost) {
        usualColors.leftBoost = rgbOf(colors->environmentColor0Boost);
        usualColors.rightBoost = rgbOf(colors->environmentColor1Boost);
    }
    boostedColors = usualColors;
    boostedColors.left = usualColors.leftBoost;
    boostedColors.right = usualColors.rightBoost;
    std::ranges::sort(lasers, {}, distanceOf);
    if (rings && rings->Rings) {
        ringCount = rings->Rings.size();
    }
    findGroups();
    findEventLights();
    logger.info("The stage has {} light groups, {} rings, {} pairs of lasers", shownLights.groups.size(), ringCount, lasers.size());
}

void StageReader::findGroups() {
    for (UnityW<GlobalNamespace::LightGroup> group : allOf<GlobalNamespace::LightGroup>()) {
        if (!group->ignoreLightGroupEffectManager && group->numberOfElements > 0) {
            const auto lampCount = static_cast<std::size_t>(group->numberOfElements);
            shownLights.groups.push_back({.id = group->groupId, .lamps = std::vector<Rgb>(lampCount)});
        }
    }
    std::ranges::sort(shownLights.groups, {}, &LampGroup::id);
}

// Stages with groups also have the components for events, but no level lights them that way.
void StageReader::findEventLights() {
    for (UnityW<GlobalNamespace::LightSwitchEventEffect> effect : allOf<GlobalNamespace::LightSwitchEventEffect>()) {
        anyEventLight = effect;
        const int type = static_cast<int>(effect->eventType);
        if (shownLights.groups.empty() && type >= 0 && type < static_cast<int>(eventLights.size())) {
            eventLights.at(static_cast<std::size_t>(type)) = EventLight{.effect = effect, .lightsId = effect->lightsId};
        }
    }
}

void StageReader::look() {
    lookAtColors();
    lookAtTurns();
    if (manager) {
        lookAtLights();
    }
}

void StageReader::lookAtColors() {
    const StageLights* colors = &usualColors;
    if (anyEventLight && anyEventLight->_usingBoostColors) {
        colors = &boostedColors;
    }
    shownLights.left = colors->left;
    shownLights.right = colors->right;
    shownLights.white = colors->white;
    shownLights.leftBoost = colors->leftBoost;
    shownLights.rightBoost = colors->rightBoost;
}

void StageReader::lookAtLights() {
    for (std::size_t type = 0; type < eventLights.size(); type++) {
        if (const std::optional<EventLight>& light = eventLights.at(type)) {
            shownLights.events.at(type) = lightOf(manager->GetColorForId(light->lightsId, true));
        }
    }
    for (LampGroup& group : shownLights.groups) {
        for (std::size_t lamp = 0; lamp < group.lamps.size(); lamp++) {
            group.lamps[lamp] = lightOf(manager->GetColorForId(group.id, static_cast<int>(lamp), true));
        }
    }
}

void StageReader::lookAtTurns() {
    shownTurns.rings.clear();
    shownTurns.leftLasers.clear();
    shownTurns.rightLasers.clear();
    if (ringCount > 0 && rings) {
        ArrayW<UnityW<GlobalNamespace::TrackLaneRing>> all = rings->Rings;
        for (std::size_t index = 0; index < std::min(ringCount, all.size()); index++) {
            shownTurns.rings.push_back(all[index]->GetRotation());
        }
    }
    for (UnityW<GlobalNamespace::LightPairRotationEventEffect> laser : lasers) {
        shownTurns.leftLasers.push_back(angleOf(laser->_rotationDataL));
        shownTurns.rightLasers.push_back(angleOf(laser->_rotationDataR));
    }
}

}
