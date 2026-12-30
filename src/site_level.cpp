#include "site_level.hpp"

#include "autochart/community_levels.hpp"
#include "paths.hpp"

#include "songcore/shared/SongCore.hpp"

#include <filesystem>

namespace autochart {

std::string siteHashOfLevel(GlobalNamespace::GameplayCoreSceneSetupData* setup) {
    const auto* level = SongCore::API::Loading::GetLevelByLevelID(static_cast<std::string>(setup->beatmapLevel->levelID));
    if (!level) {
        return "";
    }
    std::filesystem::path folder(static_cast<std::string>(level->get_customLevelPath()));
    if (folder.filename().empty()) {
        folder = folder.parent_path();
    }
    return InstalledVersions(paths::communityVersions).hashOf(folder.filename().string());
}

}
