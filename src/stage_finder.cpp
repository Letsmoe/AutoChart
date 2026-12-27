#include "stage_finder.hpp"

#include "main.hpp"

#include "GlobalNamespace/LightWithIdManager.hpp"
#include "GlobalNamespace/LightWithIdMonoBehaviour.hpp"
#include "GlobalNamespace/LightWithIds.hpp"
#include "UnityEngine/FindObjectsInactive.hpp"
#include "UnityEngine/FindObjectsSortMode.hpp"
#include "UnityEngine/Object.hpp"
#include "UnityEngine/SceneManagement/SceneManager.hpp"
#include "Zenject/SceneContext.hpp"

#include <algorithm>

namespace autochart {
namespace {

using GlobalNamespace::TrackLaneRing;
using GlobalNamespace::TrackLaneRingsManager;
using UnityEngine::GameObject;
using UnityEngine::Transform;
using UnityEngine::SceneManagement::Scene;
using UnityEngine::SceneManagement::SceneManager;

// Objects with all that belongs to them. A file of a few bytes could ask for a stage as large as wanted.
constexpr std::size_t mostDuplicatedObjects = 50'000;

template <typename Component>
ArrayW<Component*> allOnStages() {
    return UnityEngine::Object::FindObjectsByType<Component*>(UnityEngine::FindObjectsInactive::Include,
                                                              UnityEngine::FindObjectsSortMode::None);
}

template <typename Component>
ArrayW<Component*> allIn(GameObject* object) {
    return object->GetComponentsInChildren<Component*>(true);
}

bool isStage(std::string_view sceneName) {
    return sceneName.contains("Environment") && !sceneName.contains("Menu");
}

std::string pathBelow(const std::string& path, Transform* place) {
    return path + ".[" + std::to_string(place->GetSiblingIndex()) + "]" + static_cast<std::string>(place->get_name());
}

std::string pathOf(Transform* place) {
    UnityW<Transform> parent = place->get_parent();
    if (!parent) {
        return pathBelow(static_cast<std::string>(place->get_gameObject()->get_scene().get_name()), place);
    }
    return pathBelow(pathOf(parent), place);
}

// Its parts do not start before it has a place that is active.
GameObject* sleepingCopy(GameObject* original) {
    GameObject* bed = GameObject::New_ctor("AutoChartDuplicates");
    bed->SetActive(false);
    SceneManager::MoveGameObjectToScene(bed, original->get_scene());
    GameObject* copy = UnityEngine::Object::Instantiate<GameObject*>(original, bed->get_transform().ptr(), false);
    // It goes after the frame, when the copy has left it.
    UnityEngine::Object::Destroy(bed);
    return copy;
}

// Unity copies only what its editor shows, not where the game has got to with a ring.
void copyState(TrackLaneRing* ring, TrackLaneRing* copy) {
    copy->_transform = copy->get_transform();
    copy->_positionOffset = ring->_positionOffset;
    copy->_prevRotZ = ring->_prevRotZ;
    copy->_rotZ = ring->_rotZ;
    copy->_destRotZ = ring->_destRotZ;
    copy->_rotationSpeed = ring->_rotationSpeed;
    copy->_prevPosZ = ring->_prevPosZ;
    copy->_posZ = ring->_posZ;
    copy->_destPosZ = ring->_destPosZ;
    copy->_moveSpeed = ring->_moveSpeed;
}

// Whatever their container gives them, copies of lights belong to the manager of the original.
template <typename Light>
void shareManager(GameObject* original, GameObject* copy) {
    const ArrayW<Light*> lights = allIn<Light>(original);
    const ArrayW<Light*> copies = allIn<Light>(copy);
    for (std::size_t index = 0; index < std::min(lights.size(), copies.size()); index++) {
        copies[index]->_lightManager = lights[index]->_lightManager;
    }
}

void destroyAll(const ArrayW<TrackLaneRing*>& rings) {
    for (TrackLaneRing* ring : rings) {
        UnityEngine::Object::DestroyImmediate(ring->get_gameObject());
    }
}

// The copy of what spawns rings spawns its own.
void removeSpawnedRings(GameObject* copy) {
    for (TrackLaneRingsManager* manager : allIn<TrackLaneRingsManager>(copy)) {
        if (manager->_spawnAsChildren) {
            destroyAll(allIn<TrackLaneRing>(manager->get_gameObject()));
        }
    }
}

Zenject::DiContainer* containerOf(GameObject* object, Zenject::DiContainer* other) {
    for (UnityW<GameObject> root : object->get_scene().GetRootGameObjects()) {
        UnityW<Zenject::SceneContext> context = root->GetComponentInChildren<Zenject::SceneContext*>(true);
        if (context && context->get_Container()) {
            return context->get_Container();
        }
    }
    return other;
}

bool holds(TrackLaneRingsManager* manager, TrackLaneRing* ring) {
    const ArrayW<UnityW<TrackLaneRing>> rings = manager->_rings;
    return rings && std::ranges::any_of(rings, [&](UnityW<TrackLaneRing> other) { return other.unsafe_ptr() == ring; });
}

}

void StageAdditions::remove() {
    for (Rings& rings : longerRings) {
        if (rings.manager) {
            rings.manager->_rings = rings.usual.ptr();
        }
    }
    for (const safe_ptr<GameObject*>& duplicate : duplicates) {
        if (duplicate) {
            UnityEngine::Object::Destroy(duplicate.ptr());
        }
    }
    longerRings.clear();
    duplicates.clear();
}

StageFinder::StageFinder(StageAdditions& additions, Zenject::DiContainer* container) : additions(additions), container(container) {
    for (int index = 0; index < SceneManager::get_sceneCount(); index++) {
        Scene scene = SceneManager::GetSceneAt(index);
        const std::string name = static_cast<std::string>(scene.get_name());
        if (scene.get_isLoaded() && isStage(name)) {
            addScene(scene, name);
        }
    }
    // Some stages have them in another scene.
    for (TrackLaneRing* ring : allOnStages<TrackLaneRing>()) {
        if (!known.contains(ring->get_transform().ptr())) {
            addAll(ring->get_transform(), pathOf(ring->get_transform()));
        }
    }
}

std::vector<GameObject*> StageFinder::find(const StageSearch& search) const {
    std::vector<GameObject*> found;
    for (const std::size_t index : paths.find(search)) {
        found.push_back(objects[index].ptr());
    }
    return found;
}

GameObject* StageFinder::duplicate(GameObject* original) {
    const std::size_t size = allIn<Transform>(original).size();
    if (duplicated + size > mostDuplicatedObjects) {
        return nullptr;
    }
    duplicated += size;
    UnityW<Transform> parent = original->get_transform()->get_parent();
    GameObject* copy = sleepingCopy(original);
    additions.duplicates.emplace_back(copy);
    prepare(original, copy);
    copy->get_transform()->SetParent(parent, false);
    addAll(copy->get_transform(), pathOf(copy->get_transform()));
    return copy;
}

void StageFinder::addScene(Scene scene, const std::string& name) {
    for (UnityW<GameObject> root : scene.GetRootGameObjects()) {
        addAll(root->get_transform(), pathBelow(name, root->get_transform()));
    }
}

void StageFinder::addAll(Transform* place, const std::string& path) {
    known.insert(place);
    objects.emplace_back(place->get_gameObject());
    paths.add(path);
    for (int index = 0; index < place->get_childCount(); index++) {
        UnityW<Transform> child = place->GetChild(index);
        addAll(child, pathBelow(path, child));
    }
}

void StageFinder::prepare(GameObject* original, GameObject* copy) {
    removeSpawnedRings(copy);
    containerOf(original, container)->InjectGameObject(copy);
    shareManager<GlobalNamespace::LightWithIdMonoBehaviour>(original, copy);
    shareManager<GlobalNamespace::LightWithIds>(original, copy);
    const ArrayW<TrackLaneRing*> rings = allIn<TrackLaneRing>(original);
    const ArrayW<TrackLaneRing*> copies = allIn<TrackLaneRing>(copy);
    if (rings.size() != copies.size()) {
        return;
    }
    for (std::size_t index = 0; index < rings.size(); index++) {
        copyState(rings[index], copies[index]);
        joinManager(rings[index], copies[index]);
    }
}

// The copy of a ring turns with the original.
void StageFinder::joinManager(TrackLaneRing* ring, TrackLaneRing* copy) {
    for (TrackLaneRingsManager* manager : allOnStages<TrackLaneRingsManager>()) {
        if (!holds(manager, ring)) {
            continue;
        }
        rememberRings(manager);
        const ArrayW<UnityW<TrackLaneRing>> rings = manager->_rings;
        ArrayW<UnityW<TrackLaneRing>> longer(rings.size() + 1);
        std::ranges::copy(rings, longer.begin());
        longer[rings.size()] = copy;
        manager->_rings = longer;
        return;
    }
}

void StageFinder::rememberRings(TrackLaneRingsManager* manager) {
    const bool isKnown = std::ranges::any_of(additions.longerRings, [&](const auto& rings) { return rings.manager.ptr() == manager; });
    if (!isKnown) {
        additions.longerRings.push_back({.manager = manager, .usual = static_cast<Array<UnityW<TrackLaneRing>>*>(manager->_rings)});
    }
}

}
