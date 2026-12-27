#include "stage_dimmer.hpp"

#include "main.hpp"

#include "GlobalNamespace/ILightWithId.hpp"
#include "UnityEngine/Canvas.hpp"
#include "UnityEngine/Color.hpp"
#include "UnityEngine/FindObjectsInactive.hpp"
#include "UnityEngine/FindObjectsSortMode.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/SceneManagement/Scene.hpp"
#include "UnityEngine/Transform.hpp"

#include <string_view>

namespace autochart {
namespace {

using LightMapData = GlobalNamespace::LightWithIdManager_LightMapData;

constexpr std::string_view stageName = "Environment";
constexpr std::string_view platformName = "PlayersPlace";

bool isPartOfPlatform(UnityEngine::Renderer* renderer) {
    UnityW<UnityEngine::Transform> place = renderer->get_transform();
    while (place) {
        if (static_cast<std::string>(place->get_name()) == platformName) {
            return true;
        }
        place = place->get_parent();
    }
    return false;
}

bool isPartOfDisplay(UnityEngine::Renderer* renderer) {
    return static_cast<bool>(UnityW<UnityEngine::Canvas>(renderer->GetComponentInParent<UnityEngine::Canvas*>(true)));
}

void dimLight(LightMapData* light, float brightness) {
    if (!light || !light->hasColor || !light->lightInstances) {
        return;
    }
    UnityEngine::Color color = light->color;
    color.a *= brightness;
    if (brightness == 0) {
        color = {0, 0, 0, 0};
    }
    for (GlobalNamespace::ILightWithId* instance : light->lightInstances) {
        if (instance && instance->get_isRegistered()) {
            instance->ColorWasSet(color);
        }
    }
}

void dimAll(const ArrayW<LightMapData*>& lights, float brightness) {
    if (!lights) {
        return;
    }
    for (LightMapData* light : lights) {
        dimLight(light, brightness);
    }
}

}

StageDimmer::StageDimmer() {
    UnityW<UnityEngine::GameObject> root = UnityEngine::GameObject::Find(stageName);
    if (!root) {
        logger.error("Found no stage to hide");
        return;
    }
    const UnityEngine::SceneManagement::Scene scene = root->get_scene();
    for (UnityEngine::Renderer* renderer : UnityEngine::Object::FindObjectsByType<UnityEngine::Renderer*>(
             UnityEngine::FindObjectsInactive::Include, UnityEngine::FindObjectsSortMode::None)) {
        const bool isOnStage = UnityEngine::SceneManagement::Scene::op_Equality(renderer->get_gameObject()->get_scene(), scene);
        if (isOnStage && !isPartOfPlatform(renderer) && !isPartOfDisplay(renderer)) {
            stage.emplace_back(renderer);
        }
    }
    hidden.reserve(stage.size());
}

StageDimmer::~StageDimmer() {
    try {
        setBrightness(1);
        if (dimmed) {
            dimLights(dimmed.ptr());
        }
    } catch (const std::exception& failure) {
        logger.error("Could not light the stage again: {}", failure.what());
    }
}

void StageDimmer::setBrightness(float value) {
    if (value == brightness) {
        return;
    }
    if (value == 0) {
        hideStage();
    }
    if (brightness == 0) {
        showStage();
    }
    brightness = value;
}

void StageDimmer::dimLights(GlobalNamespace::LightWithIdManager* manager) {
    const bool isUndimmed = brightness == 1 && shownBrightness == 1;
    const bool isUnchanged = brightness == shownBrightness && !manager->_didChangeSomeColorsThisFrame;
    if (isUndimmed || isUnchanged) {
        return;
    }
    dimmed = manager;
    dimAll(manager->_oldMapping, brightness);
    if (manager->_newMapping) {
        for (const ArrayW<LightMapData*>& group : manager->_newMapping) {
            dimAll(group, brightness);
        }
    }
    manager->_didChangeSomeColorsThisFrame = true;
    shownBrightness = brightness;
}

void StageDimmer::hideStage() {
    for (safe_ptr<UnityEngine::Renderer*>& renderer : stage) {
        if (renderer && renderer->get_enabled()) {
            renderer->set_enabled(false);
            hidden.push_back(renderer);
        }
    }
}

void StageDimmer::showStage() {
    for (safe_ptr<UnityEngine::Renderer*>& renderer : hidden) {
        if (renderer) {
            renderer->set_enabled(true);
        }
    }
    hidden.clear();
}

}
