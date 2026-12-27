#pragma once

#include "decoration/stage_search.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"

#include "GlobalNamespace/TrackLaneRing.hpp"
#include "GlobalNamespace/TrackLaneRingsManager.hpp"
#include "UnityEngine/GameObject.hpp"
#include "UnityEngine/SceneManagement/Scene.hpp"
#include "UnityEngine/Transform.hpp"
#include "Zenject/DiContainer.hpp"

#include <unordered_set>

namespace autochart {

// What has to be undone for the next level.
struct StageAdditions {
    struct Rings {
        safe_ptr<GlobalNamespace::TrackLaneRingsManager*> manager;
        safe_ptr<Array<UnityW<GlobalNamespace::TrackLaneRing>>*> usual;
    };

    std::vector<safe_ptr<UnityEngine::GameObject*>> duplicates;
    // Those that got duplicated rings.
    std::vector<Rings> longerRings;

    void remove();
};

// Knows the paths of all objects of the running level's stage, and makes duplicates of them. Main thread only.
class StageFinder {
public:
    // container brings duplicates what they need from the game if their scene has none of its own.
    StageFinder(StageAdditions& additions, Zenject::DiContainer* container);

    std::vector<UnityEngine::GameObject*> find(const StageSearch& search) const;

    // Null if there are too many already. The duplicate can be found from then on.
    UnityEngine::GameObject* duplicate(UnityEngine::GameObject* original);

private:
    void addScene(UnityEngine::SceneManagement::Scene scene, const std::string& name);
    void addAll(UnityEngine::Transform* place, const std::string& path);
    void prepare(UnityEngine::GameObject* original, UnityEngine::GameObject* copy);
    void joinManager(GlobalNamespace::TrackLaneRing* ring, GlobalNamespace::TrackLaneRing* copy);
    void rememberRings(GlobalNamespace::TrackLaneRingsManager* manager);

    StageAdditions& additions;
    Zenject::DiContainer* container;
    StagePaths paths;
    // In the same order.
    std::vector<safe_ptr<UnityEngine::GameObject*>> objects;
    std::unordered_set<UnityEngine::Transform*> known;
    std::size_t duplicated = 0;
};

}
