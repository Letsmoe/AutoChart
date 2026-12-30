#pragma once

#include "autochart/community_levels.hpp"

#include <nlohmann/json.hpp>

#include <optional>
#include <string>

namespace autochart {

// A level as the site lists it. Empty if the mod cannot play it. Files are only taken from filesAddress. Throws
// nlohmann::json::exception for an entry of another shape.
std::optional<CommunityLevel> readListedLevel(const nlohmann::json& entry, const std::string& filesAddress);

// Empty for names that are none of a difficulty.
std::optional<Difficulty> difficultyNamed(const std::string& name);

}
