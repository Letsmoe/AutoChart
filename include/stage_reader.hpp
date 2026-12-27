#pragma once

#include "decoration/element_light.hpp"
#include "decoration/element_placement.hpp"

#include "GlobalNamespace/ColorScheme.hpp"
#include "GlobalNamespace/LightGroup.hpp"
#include "GlobalNamespace/LightPairRotationEventEffect.hpp"
#include "GlobalNamespace/LightSwitchEventEffect.hpp"
#include "GlobalNamespace/LightWithIdManager.hpp"
#include "GlobalNamespace/TrackLaneRingsManager.hpp"

#include <vector>

namespace autochart {

// Looks at what the lights, rings and lasers of the running level's stage do. Main thread only.
class StageReader {
public:
    // Finds them, so the stage has to be loaded. They must not be used after it is gone.
    explicit StageReader(GlobalNamespace::ColorScheme* colors);

    void look();
    // As they were at the last look.
    const StageLights& lights() const {
        return shownLights;
    }
    const StageTurns& turns() const {
        return shownTurns;
    }

private:
    struct EventLight {
        UnityW<GlobalNamespace::LightSwitchEventEffect> effect;
        int lightsId;
    };

    void findEventLights();
    void findGroups();
    void lookAtColors();
    void lookAtLights();
    void lookAtTurns();

    StageLights usualColors;
    StageLights boostedColors;
    // What was seen last. Kept, so that looking again allocates nothing.
    StageLights shownLights;
    StageTurns shownTurns;
    UnityW<GlobalNamespace::LightWithIdManager> manager;
    // By event type.
    std::array<std::optional<EventLight>, 5> eventLights;
    UnityW<GlobalNamespace::LightSwitchEventEffect> anyEventLight;
    UnityW<GlobalNamespace::TrackLaneRingsManager> rings;
    // Without the duplicates that a show adds behind them.
    std::size_t ringCount = 0;
    std::vector<UnityW<GlobalNamespace::LightPairRotationEventEffect>> lasers;
};

}
