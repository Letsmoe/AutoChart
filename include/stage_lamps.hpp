#pragma once

#include "decoration/stage_pose.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"

#include "GlobalNamespace/ILightWithId.hpp"
#include "GlobalNamespace/LightWithIdManager.hpp"
#include "GlobalNamespace/TubeBloomPrePassLight.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/Transform.hpp"

#include <unordered_map>

namespace autochart {

// The lamps of the objects of the stage that a show changes. Main thread only.
class StageLamps {
public:
    // which are the parts of the show that change the object. Only a relit one takes their colour and brightness;
    // the haze of its tubes follows the show in any case.
    void add(const std::vector<std::size_t>& which, bool isRelit, UnityEngine::GameObject* object);
    // Before the manager tells that its lights have changed. shares are what the flash limit leaves of each part.
    void light(std::span<const StagePart> parts, std::span<const float> shares, float stageBrightness,
               GlobalNamespace::LightWithIdManager* manager);
    // Gives the lamps back to the game.
    void restore();

private:
    using LightMapData = GlobalNamespace::LightWithIdManager_LightMapData;

    struct Lamp {
        safe_ptr<GlobalNamespace::ILightWithId*> light;
        // The object of the light, so it tells whether that is still there.
        safe_ptr<UnityEngine::Transform*> place;
        // Holds the colour the game gives it.
        safe_ptr<LightMapData*> data;
    };

    struct Tube {
        safe_ptr<GlobalNamespace::TubeBloomPrePassLight*> light;
        float usualGlow = 1;
    };

    struct Lighting {
        // Missing if the show leaves the lamps as they are.
        std::optional<float> brightness;
        std::optional<Rgb> color;
        float glow = 1;

        bool operator==(const Lighting&) const = default;
    };

    struct Object {
        std::vector<std::size_t> parts;
        bool isRelit = false;
        safe_ptr<UnityEngine::Transform*> place;
        std::vector<Lamp> lamps;
        std::vector<Tube> tubes;
        Lighting lighting;
        // Whether its lamps have been looked for since it could first be seen, or need not be.
        bool hasLamps = false;

        bool canBeSeen() const {
            return lighting.brightness.value_or(1) > 0;
        }
    };

    static Lighting lightingOf(const Object& object, std::span<const StagePart> parts, std::span<const float> shares);
    static void setGlow(Object& object, float glow);
    static void setColor(const Lamp& lamp, const Lighting& lighting, float stageBrightness);
    // True in the frame in which it has found new ones.
    bool lookForLamps(GlobalNamespace::LightWithIdManager* manager);
    void findLamps(GlobalNamespace::LightWithIdManager* manager);
    void addAllLamps(const ArrayW<LightMapData*>& lights);
    void addLamps(LightMapData* data);
    void addLamp(LightMapData* data, GlobalNamespace::ILightWithId* light, UnityEngine::Transform* place);

    std::vector<Object> objects;
    // Which object a place in the stage belongs to.
    std::unordered_map<UnityEngine::Transform*, std::size_t> byPlace;
    // The manager knows only lights that have started and are switched on.
    int framesUntilLook = 0;
    float shownStageBrightness = 1;
};

}
