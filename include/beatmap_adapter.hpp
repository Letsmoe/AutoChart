#pragma once

#include "autochart/accessibility.hpp"

#include "GlobalNamespace/IReadonlyBeatmapData.hpp"

namespace autochart {

// A changed copy of the level's data. The given data stays as it is.
GlobalNamespace::IReadonlyBeatmapData* adaptedBeatmapData(GlobalNamespace::IReadonlyBeatmapData* data, const AccessibleOptions& options,
                                                          Difficulty difficulty);

}
