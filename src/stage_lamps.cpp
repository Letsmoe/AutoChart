#include "stage_lamps.hpp"

#include "GlobalNamespace/LightWithIdMonoBehaviour.hpp"
#include "GlobalNamespace/LightWithIds.hpp"

#include <algorithm>

namespace autochart {
namespace {

using GlobalNamespace::ILightWithId;
using GlobalNamespace::LightWithIdMonoBehaviour;
using GlobalNamespace::LightWithIds_LightWithId;
using GlobalNamespace::TubeBloomPrePassLight;
using UnityEngine::Transform;

constexpr int framesToStart = 2;

// Null for a light that belongs to no object.
UnityW<Transform> placeOf(ILightWithId* light) {
    if (auto* lamp = i2c::try_cast<LightWithIdMonoBehaviour*>(light)) {
        return lamp->get_transform();
    }
    auto* part = i2c::try_cast<LightWithIds_LightWithId*>(light);
    if (part && part->_parentLightWithIds) {
        return part->_parentLightWithIds->get_transform();
    }
    return nullptr;
}

}

void StageLamps::add(const std::vector<std::size_t>& which, bool isRelit, UnityEngine::GameObject* object) {
    Object added{.parts = which, .isRelit = isRelit, .place = object->get_transform().ptr(), .lighting = {}, .hasLamps = !isRelit};
    for (TubeBloomPrePassLight* tube : object->GetComponentsInChildren<TubeBloomPrePassLight*>(true)) {
        added.tubes.push_back({.light = tube, .usualGlow = tube->get_bloomFogIntensityMultiplier()});
    }
    if (!isRelit && added.tubes.empty()) {
        return;
    }
    byPlace.emplace(added.place.ptr(), objects.size());
    objects.push_back(std::move(added));
}

bool StageLamps::lookForLamps(GlobalNamespace::LightWithIdManager* manager) {
    if (framesUntilLook == 0) {
        const bool isIncomplete = std::ranges::any_of(objects, [](const Object& object) { return !object.hasLamps && object.canBeSeen(); });
        framesUntilLook = framesToStart * static_cast<int>(isIncomplete);
        return false;
    }
    framesUntilLook--;
    if (framesUntilLook > 0) {
        return false;
    }
    findLamps(manager);
    return true;
}

void StageLamps::light(std::span<const StagePart> parts, std::span<const float> shares, float stageBrightness,
                       GlobalNamespace::LightWithIdManager* manager) {
    if (objects.empty()) {
        return;
    }
    const bool haveNewLamps = lookForLamps(manager);
    const bool haveAllChanged = haveNewLamps || manager->_didChangeSomeColorsThisFrame || stageBrightness != shownStageBrightness;
    shownStageBrightness = stageBrightness;
    for (Object& object : objects) {
        const Lighting lighting = lightingOf(object, parts, shares);
        const bool isUntouched = lighting == Lighting{} && object.lighting == Lighting{};
        if (isUntouched || (!haveAllChanged && lighting == object.lighting)) {
            continue;
        }
        setGlow(object, lighting.glow);
        object.lighting = lighting;
        std::ranges::for_each(object.lamps, [&](const Lamp& lamp) { setColor(lamp, lighting, stageBrightness); });
    }
}

// The flash limit counts every part by itself, so the one that is held back most decides.
StageLamps::Lighting StageLamps::lightingOf(const Object& object, std::span<const StagePart> parts, std::span<const float> shares) {
    const StagePart part = mergedPart(parts, object.parts);
    Lighting lighting{.brightness = std::nullopt, .color = std::nullopt, .glow = part.glow.value_or(1)};
    if (!object.isRelit || (!part.brightness && !part.color)) {
        return lighting;
    }
    float share = 1;
    for (const std::size_t index : object.parts) {
        share = std::min(share, shares[index]);
    }
    lighting.brightness = part.brightness.value_or(1) * share;
    lighting.color = part.color;
    return lighting;
}

void StageLamps::setGlow(Object& object, float glow) {
    if (glow == object.lighting.glow) {
        return;
    }
    for (Tube& tube : object.tubes) {
        if (tube.light) {
            tube.light->set_bloomFogIntensityMultiplier(tube.usualGlow * glow);
        }
    }
}

// The game keeps the brightness of a light in the alpha value of its colour.
void StageLamps::setColor(const Lamp& lamp, const Lighting& lighting, float stageBrightness) {
    if (!lamp.place || !lamp.light.ptr()->get_isRegistered()) {
        return;
    }
    UnityEngine::Color color = lamp.data.ptr()->color;
    if (lighting.color) {
        const auto& [red, green, blue] = *lighting.color;
        color = {red, green, blue, 1};
    }
    color.a = lighting.brightness.value_or(color.a) * stageBrightness;
    lamp.light.ptr()->ColorWasSet(color);
}

void StageLamps::restore() {
    for (Object& object : objects) {
        setGlow(object, 1);
        std::ranges::for_each(object.lamps, [](const Lamp& lamp) { setColor(lamp, {}, 1); });
    }
}

void StageLamps::findLamps(GlobalNamespace::LightWithIdManager* manager) {
    addAllLamps(manager->_oldMapping);
    if (manager->_newMapping) {
        std::ranges::for_each(manager->_newMapping, [&](const ArrayW<LightMapData*>& lights) { addAllLamps(lights); });
    }
    for (Object& object : objects) {
        object.hasLamps = object.hasLamps || object.canBeSeen();
    }
}

void StageLamps::addAllLamps(const ArrayW<LightMapData*>& lights) {
    if (lights) {
        std::ranges::for_each(lights, [&](LightMapData* data) { addLamps(data); });
    }
}

void StageLamps::addLamps(LightMapData* data) {
    if (!data || !data->lightInstances) {
        return;
    }
    for (ILightWithId* light : data->lightInstances) {
        if (!light) {
            continue;
        }
        if (UnityW<Transform> place = placeOf(light)) {
            addLamp(data, light, place);
        }
    }
}

void StageLamps::addLamp(LightMapData* data, ILightWithId* light, Transform* place) {
    for (UnityW<Transform> above = place; above; above = above->get_parent()) {
        const auto entry = byPlace.find(above.ptr());
        if (entry == byPlace.end()) {
            continue;
        }
        Object& object = objects[entry->second];
        if (!object.hasLamps && object.canBeSeen()) {
            object.lamps.push_back({.light = light, .place = place, .data = data});
        }
    }
}

}
