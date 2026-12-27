#pragma once

#include "decoration/stage_pose.hpp"
#include "stage_finder.hpp"
#include "stage_lamps.hpp"

#include "GlobalNamespace/LightPairRotationEventEffect.hpp"
#include "GlobalNamespace/LightRotationEventEffect.hpp"
#include "GlobalNamespace/ParametricBoxController.hpp"

namespace autochart {

// The parts of the running level's stage that a show hides, moves, multiplies and lights. Main thread only.
class StageObjects {
public:
    // Finds and duplicates them, so the stage has to be loaded and started. container brings duplicates what they
    // need from the game if their scene has none of its own.
    StageObjects(const ElementShow& show, std::span<const StagePart> parts, Zenject::DiContainer* container);
    // Puts everything back that is still there.
    ~StageObjects();
    StageObjects(const StageObjects&) = delete;
    StageObjects& operator=(const StageObjects&) = delete;

    // Where they are and whether they can be seen.
    void apply(std::span<const StagePart> parts);
    // Before the manager tells that its lights have changed. shares are what the flash limit leaves of each part.
    void light(std::span<const StagePart> parts, std::span<const float> shares, float stageBrightness,
               GlobalNamespace::LightWithIdManager* manager) {
        lamps.light(parts, shares, stageBrightness, manager);
    }
    // After the game itself has moved its rings or a box.
    void followRings();
    void followBox(GlobalNamespace::ParametricBoxController* box);

private:
    using LaserTurn = GlobalNamespace::LightPairRotationEventEffect_RotationData;

    // What the game keeps to move an object itself, each null if it does not.
    struct Movers {
        safe_ptr<GlobalNamespace::TrackLaneRing*> ring;
        UnityEngine::Vector3 ringOffset{};
        float ringDepth = 0;
        safe_ptr<GlobalNamespace::ParametricBoxController*> box;
        safe_ptr<GlobalNamespace::LightRotationEventEffect*> turner;
        safe_ptr<LaserTurn*> laser;
    };

    struct Target {
        // Of the show, all that change this object, in the order of the file.
        std::vector<std::size_t> parts;
        bool isRelit = false;
        safe_ptr<UnityEngine::GameObject*> object;
        safe_ptr<UnityEngine::Transform*> place;
        bool wasActive = true;
        bool isActive = true;
        StagePose rest;
        UnityEngine::Vector3 restPosition{};
        UnityEngine::Quaternion restRotation{};
        // What the show said last.
        StagePart shown;
        Movers movers;
        // What the game's turning of a ring goes on from.
        std::optional<UnityEngine::Quaternion> ringTurn;
        UnityEngine::Quaternion lastRingTurn{};
    };

    void findObjects(const ElementShow& show, std::span<const StagePart> parts, StageFinder& finder);
    Target& targetOf(UnityEngine::GameObject* object);
    static Movers moversOf(UnityEngine::GameObject* object);
    void findBoxes();
    void findLasers();
    void findLaser(LaserTurn* turn);
    void applyTo(Target& target, const StagePart& part);
    static void moveTo(Target& target, const StagePart& part);
    static void moveRing(Target& target, bool isMoved, bool isTurned);
    static void startTurnsFrom(const Target& target, const UnityEngine::Quaternion& rotation);
    static void restore(Target& target);

    StageAdditions additions;
    std::vector<Target> targets;
    std::unordered_map<UnityEngine::GameObject*, std::size_t> targetsByObject;
    std::unordered_map<GlobalNamespace::ParametricBoxController*, std::size_t> targetsWithBox;
    StageLamps lamps;
};

}
