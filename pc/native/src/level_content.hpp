#pragma once

#include "autochart/community_levels.hpp"

#include <nlohmann/json.hpp>

#include <span>

// The site's levels in the requests and answers of jobs.
namespace autochart::pc {

nlohmann::json contentOf(const CommunityLevel& level);

// As much of it as downloading and telling levels apart needs.
CommunityLevel levelIn(const nlohmann::json& content);

// Writes down which version its folder holds.
void rememberLevel(const std::filesystem::path& versions, const CommunityLevel& level);

// The same for those that are in the game already, if the request names the "levelsFolder" and the "versions".
void rememberInstalled(const nlohmann::json& request, std::span<const CommunityLevel> levels);

}
