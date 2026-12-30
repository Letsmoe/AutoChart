#include "level_files.hpp"

#include "autochart/path_text.hpp"

#include <fstream>

namespace autochart {

nlohmann::json readJsonFile(const std::filesystem::path& file) {
    std::ifstream content(file, std::ios::binary);
    if (!content) {
        return {};
    }
    const nlohmann::json parsed = nlohmann::json::parse(content, nullptr, false);
    if (parsed.is_discarded()) {
        return {};
    }
    return parsed;
}

std::filesystem::path fileIn(const std::filesystem::path& folder, const std::string& name) {
    const std::filesystem::path file = utf8Path(name);
    if (name.empty() || file != file.filename()) {
        return {};
    }
    std::error_code failure;
    if (!std::filesystem::is_regular_file(folder / file, failure)) {
        return {};
    }
    return folder / file;
}

}
