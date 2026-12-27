#include "decoration/recommended_saber.hpp"

#include "autochart/errors.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>

namespace autochart {
namespace {

using Json = nlohmann::json;

constexpr int formatVersion = 1;
constexpr std::size_t maxSaberIdLength = 40;

// It becomes part of a file's name.
bool isGoodId(const std::string& id) {
    return !id.empty() && id.size() <= maxSaberIdLength &&
           std::ranges::all_of(id, [](unsigned char character) { return std::isalnum(character); });
}

RecommendedSaber readSaber(const Json& stored) {
    const std::string source = stored.at("source").get<std::string>();
    const std::string id = stored.at("id").get<std::string>();
    if (stored.at("version") != formatVersion || (source != "own" && source != "published") || !isGoodId(id)) {
        throw UserError("The saber this level recommends cannot be read");
    }
    return {.isOwn = source == "own", .id = id};
}

}

std::optional<RecommendedSaber> readRecommendedSaber(std::string_view infoFile) {
    try {
        const Json info = Json::parse(infoFile);
        const auto customData = info.find("_customData");
        if (customData == info.end() || !customData->contains("_autoChartSaber")) {
            return std::nullopt;
        }
        return readSaber(customData->at("_autoChartSaber"));
    } catch (const Json::exception&) {
        throw UserError("The saber this level recommends cannot be read");
    }
}

}
