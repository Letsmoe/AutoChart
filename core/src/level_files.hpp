#pragma once

#include <nlohmann/json.hpp>

#include <filesystem>
#include <string>

namespace autochart {

// Null if the file is missing or holds no JSON.
nlohmann::json readJsonFile(const std::filesystem::path& file);

// A name from a level's files must stay inside its folder. Empty if there is no such file.
std::filesystem::path fileIn(const std::filesystem::path& folder, const std::string& name);

}
