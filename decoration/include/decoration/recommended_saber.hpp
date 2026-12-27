#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace autochart {

// The saber a mapper recommends for a level, which the site keeps in its Info.dat.
struct RecommendedSaber {
    // One of AutoChart's own designs rather than one from the site.
    bool isOwn = true;
    std::string id;
};

// None if the level recommends none. Throws UserError if the site would refuse the level.
std::optional<RecommendedSaber> readRecommendedSaber(std::string_view infoFile);

}
