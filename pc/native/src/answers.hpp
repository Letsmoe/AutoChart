#pragma once

#include <nlohmann/json.hpp>

#include <string>

namespace autochart::pc {

// Answers a question of autochart_ask. Throws UserError for an unknown kind, and Json::exception.
nlohmann::json answerTo(const std::string& kind, const nlohmann::json& request);

}
