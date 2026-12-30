#pragma once

#include "GlobalNamespace/GameplayCoreSceneSetupData.hpp"

#include <string>

namespace autochart {

// The hash of the zip of the level that is being set up. Empty for levels that did not come from the site.
std::string siteHashOfLevel(GlobalNamespace::GameplayCoreSceneSetupData* setup);

}
