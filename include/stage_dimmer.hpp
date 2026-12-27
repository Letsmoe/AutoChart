#pragma once

#include "beatsaber-hook/shared/safeptr.hpp"

#include "GlobalNamespace/LightWithIdManager.hpp"
#include "UnityEngine/Renderer.hpp"

#include <vector>

namespace autochart {

// Makes the lights of the running level's stage darker, down to a stage that is not there. Main thread only.
class StageDimmer {
public:
    // Finds what belongs to the stage, so it has to be loaded. Must not be used after it is gone.
    StageDimmer();
    // Lights again what is still there, because a level goes on without a show that fails.
    ~StageDimmer();
    StageDimmer(const StageDimmer&) = delete;
    StageDimmer& operator=(const StageDimmer&) = delete;

    // From 0 to 1. At 0 everything but the player's platform and the displays disappears.
    void setBrightness(float value);
    // Before the manager tells that its lights have changed. It keeps their full colours, only the lights get darker.
    void dimLights(GlobalNamespace::LightWithIdManager* manager);

private:
    void hideStage();
    void showStage();

    float brightness = 1;
    float shownBrightness = 1;
    // Whose lights are darker than the game wants them.
    safe_ptr<GlobalNamespace::LightWithIdManager*> dimmed;
    std::vector<safe_ptr<UnityEngine::Renderer*>> stage;
    // Only what was switched on before.
    std::vector<safe_ptr<UnityEngine::Renderer*>> hidden;
};

}
