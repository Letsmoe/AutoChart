#pragma once

#include "decoration/show_scene.hpp"

#include "beatsaber-hook/shared/safeptr.hpp"

#include "GlobalNamespace/BloomFogEnvironmentParams.hpp"
#include "GlobalNamespace/BloomFogSO.hpp"

namespace autochart {

// The fog of the running level's stage. Main thread only.
class StageFog {
public:
    // Finds it, so the stage has to be loaded.
    StageFog();
    // The game keeps its fog from level to level, so it gets back what it had.
    ~StageFog();
    StageFog(const StageFog&) = delete;
    StageFog& operator=(const StageFog&) = delete;

    void apply(const StageMood& mood);

private:
    safe_ptr<GlobalNamespace::BloomFogSO*> fog;
    safe_ptr<GlobalNamespace::BloomFogEnvironmentParams*> usual;
    // A copy, because other levels on the same stage share the usual one.
    safe_ptr<GlobalNamespace::BloomFogEnvironmentParams*> changed;
};

}
