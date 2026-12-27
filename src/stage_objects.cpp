#include "stage_objects.hpp"

#include "main.hpp"

#include "UnityEngine/FindObjectsInactive.hpp"
#include "UnityEngine/FindObjectsSortMode.hpp"
#include "UnityEngine/Object.hpp"

namespace autochart {
namespace {

using GlobalNamespace::LightPairRotationEventEffect;
using GlobalNamespace::LightRotationEventEffect;
using GlobalNamespace::ParametricBoxController;
using GlobalNamespace::TrackLaneRing;
using UnityEngine::GameObject;
using UnityEngine::Quaternion;
using UnityEngine::Transform;
using UnityEngine::Vector3;

StagePose poseOf(Transform* place) {
    const Vector3 position = place->get_position();
    const Quaternion rotation = place->get_rotation();
    const Vector3 scale = place->get_localScale();
    return {.position = {position.x, position.y, position.z},
            .rotation = {rotation.x, rotation.y, rotation.z, rotation.w},
            .scale = {scale.x, scale.y, scale.z}};
}

Vector3 vectorOf(const Triple& triple) {
    return {triple[0], triple[1], triple[2]};
}

Quaternion quaternionOf(const std::array<float, 4>& numbers) {
    return {numbers[0], numbers[1], numbers[2], numbers[3]};
}

bool isSame(const Quaternion& first, const Quaternion& second) {
    return first.x == second.x && first.y == second.y && first.z == second.z && first.w == second.w;
}

bool isInSamePlace(const StagePart& first, const StagePart& second) {
    return first.position == second.position && first.rotation == second.rotation && first.scale == second.scale &&
           first.around == second.around;
}

bool isShown(const StagePart& part, bool wasActive) {
    if (!part.brightness) {
        return wasActive;
    }
    return *part.brightness > 0;
}

// The found ones themselves, or a new duplicate of each.
std::vector<GameObject*> wantedObjects(const StageSearch& search, const std::vector<GameObject*>& found, StageFinder& finder) {
    if (!search.duplicates) {
        return found;
    }
    std::vector<GameObject*> duplicates;
    for (GameObject* original : found) {
        if (GameObject* duplicate = finder.duplicate(original)) {
            duplicates.push_back(duplicate);
        }
    }
    return duplicates;
}

}

StageObjects::StageObjects(const ElementShow& show, std::span<const StagePart> parts, Zenject::DiContainer* container) {
    if (parts.empty()) {
        return;
    }
    StageFinder finder(additions, container);
    findObjects(show, parts, finder);
    findBoxes();
    findLasers();
    for (const Target& target : targets) {
        lamps.add(target.parts, target.isRelit, target.object.ptr());
    }
    logger.info("The show changes {} objects of the stage, {} of them duplicates", targets.size(), additions.duplicates.size());
}

void StageObjects::findObjects(const ElementShow& show, std::span<const StagePart> parts, StageFinder& finder) {
    std::vector<GameObject*> found;
    std::size_t missing = 0;
    for (std::size_t index = 0; index < parts.size(); index++) {
        const StageSearch& search = show.elements[parts[index].element].stage;
        if (parts[index].copy == 0) {
            found = finder.find(search);
            missing += static_cast<std::size_t>(found.empty());
        }
        for (GameObject* object : wantedObjects(search, found, finder)) {
            Target& target = targetOf(object);
            target.parts.push_back(index);
            target.isRelit = target.isRelit || search.isRelit;
        }
    }
    if (missing > 0) {
        logger.warn("{} elements of the show name objects that this stage does not have", missing);
    }
}

StageObjects::~StageObjects() {
    try {
        lamps.restore();
        for (auto target = targets.rbegin(); target != targets.rend(); ++target) {
            restore(*target);
        }
        additions.remove();
    } catch (const std::exception& failure) {
        logger.error("Could not put the stage back: {}", failure.what());
    }
}

StageObjects::Target& StageObjects::targetOf(GameObject* object) {
    const auto [entry, isNew] = targetsByObject.emplace(object, targets.size());
    if (!isNew) {
        return targets[entry->second];
    }
    Transform* place = object->get_transform();
    const bool isActive = object->get_activeSelf();
    targets.push_back({.parts = {},
                       .object = object,
                       .place = place,
                       .wasActive = isActive,
                       .isActive = isActive,
                       .rest = poseOf(place),
                       .restPosition = place->get_localPosition(),
                       .restRotation = place->get_localRotation(),
                       .shown = {},
                       .movers = moversOf(object),
                       .ringTurn = std::nullopt});
    return targets.back();
}

void StageObjects::findBoxes() {
    for (std::size_t index = 0; index < targets.size(); index++) {
        if (targets[index].movers.box) {
            targetsWithBox[targets[index].movers.box.ptr()] = index;
        }
    }
}

StageObjects::Movers StageObjects::moversOf(GameObject* object) {
    Movers movers;
    movers.ring = object->GetComponent<TrackLaneRing*>();
    movers.box = object->GetComponent<ParametricBoxController*>();
    movers.turner = object->GetComponent<LightRotationEventEffect*>();
    if (movers.ring) {
        movers.ringOffset = movers.ring->_positionOffset;
        movers.ringDepth = movers.ring->_destPosZ;
    }
    return movers;
}

void StageObjects::findLasers() {
    for (LightPairRotationEventEffect* pair : UnityEngine::Object::FindObjectsByType<LightPairRotationEventEffect*>(
             UnityEngine::FindObjectsInactive::Include, UnityEngine::FindObjectsSortMode::None)) {
        findLaser(pair->_rotationDataL);
        findLaser(pair->_rotationDataR);
    }
}

void StageObjects::findLaser(LaserTurn* turn) {
    if (!turn || !turn->transform) {
        return;
    }
    const auto target = targetsByObject.find(turn->transform->get_gameObject().ptr());
    if (target != targetsByObject.end()) {
        targets[target->second].movers.laser = turn;
    }
}

void StageObjects::apply(std::span<const StagePart> parts) {
    for (Target& target : targets) {
        if (target.object) {
            applyTo(target, mergedPart(parts, target.parts));
        }
    }
}

void StageObjects::applyTo(Target& target, const StagePart& part) {
    const bool isWanted = isShown(part, target.wasActive);
    if (isWanted != target.isActive) {
        target.object->SetActive(isWanted);
        target.isActive = isWanted;
    }
    if (!isInSamePlace(part, target.shown)) {
        moveTo(target, part);
    }
    target.shown = part;
}

// Fields the show does not name are left to the stage, also where the game changes them itself.
void StageObjects::moveTo(Target& target, const StagePart& part) {
    const StagePose pose = movedPose(part, target.rest);
    const bool moves = isMoved(part) || isMoved(target.shown);
    const bool turns = isTurned(part) || isTurned(target.shown);
    if (moves) {
        target.place->set_position(vectorOf(pose.position));
    }
    if (turns) {
        target.place->set_rotation(quaternionOf(pose.rotation));
        startTurnsFrom(target, target.place->get_localRotation());
    }
    if (isResized(part) || isResized(target.shown)) {
        target.place->set_localScale(vectorOf(pose.scale));
    }
    if (target.movers.ring) {
        moveRing(target, moves, turns);
    }
}

// What the game does with the ring from now on comes on top.
void StageObjects::moveRing(Target& target, bool isMoved, bool isTurned) {
    if (isMoved) {
        TrackLaneRing* ring = target.movers.ring.ptr();
        ring->_positionOffset = target.place->get_localPosition();
        ring->_prevPosZ = 0;
        ring->_posZ = 0;
        ring->_destPosZ = 0;
    }
    if (isTurned) {
        target.ringTurn = target.place->get_localRotation();
        target.lastRingTurn = *target.ringTurn;
    }
}

void StageObjects::startTurnsFrom(const Target& target, const Quaternion& rotation) {
    if (target.movers.laser) {
        target.movers.laser.ptr()->startRotation = rotation;
    }
    if (target.movers.turner) {
        target.movers.turner.ptr()->_startRotation = rotation;
    }
}

void StageObjects::followRings() {
    for (Target& target : targets) {
        if (!target.ringTurn || !target.place) {
            continue;
        }
        const Quaternion now = target.place->get_localRotation();
        if (isSame(now, target.lastRingTurn)) {
            continue;
        }
        target.place->set_localRotation(Quaternion::op_Multiply(*target.ringTurn, now));
        target.lastRingTurn = target.place->get_localRotation();
    }
}

// The game sets the place and size of a box whenever its colour changes.
void StageObjects::followBox(ParametricBoxController* box) {
    const auto found = targetsWithBox.find(box);
    if (found == targetsWithBox.end()) {
        return;
    }
    Target& target = targets[found->second];
    const StagePose pose = movedPose(target.shown, target.rest);
    if (isMoved(target.shown)) {
        target.place->set_position(vectorOf(pose.position));
    }
    if (isResized(target.shown)) {
        target.place->set_localScale(vectorOf(pose.scale));
    }
}

void StageObjects::restore(Target& target) {
    if (!target.object) {
        return;
    }
    if (target.isActive != target.wasActive) {
        target.object->SetActive(target.wasActive);
    }
    if (isInSamePlace(target.shown, {})) {
        return;
    }
    target.place->set_localPosition(target.restPosition);
    target.place->set_localRotation(target.restRotation);
    target.place->set_localScale(vectorOf(target.rest.scale));
    startTurnsFrom(target, target.restRotation);
    if (target.movers.ring) {
        target.movers.ring->_positionOffset = target.movers.ringOffset;
        target.movers.ring->_destPosZ = target.movers.ringDepth;
    }
}

}
