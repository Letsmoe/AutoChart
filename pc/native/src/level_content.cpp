#include "level_content.hpp"

#include "site_requests_of_jobs.hpp"

#include <mutex>

namespace autochart::pc {
namespace {

using Json = nlohmann::json;

Json difficultiesOf(const CommunityLevel& level) {
    Json difficulties = Json::array();
    for (const CommunityDifficulty& difficulty : level.difficulties) {
        difficulties.push_back({{"name", difficultyName(difficulty.difficulty)},
                                {"notes", notesText(difficulty)},
                                {"notesPerSecond", difficulty.notesPerSecond}});
    }
    return difficulties;
}

}

Json contentOf(const CommunityLevel& level) {
    return {{"id", level.id},
            {"version", level.version},
            {"title", level.title},
            {"artist", level.artist},
            {"mapper", level.mapper},
            {"mapperText", mapperText(level)},
            {"licenceText", licenceText(level)},
            {"isAiGenerated", level.isAiGenerated},
            {"seconds", level.durationSeconds},
            {"folderName", communityFolderName(level)},
            {"difficulties", difficultiesOf(level)},
            {"coverUrl", level.coverUrl},
            {"archiveUrl", level.archiveUrl},
            {"archiveSha256", level.archiveSha256}};
}

CommunityLevel levelIn(const Json& content) {
    return {.id = content.at("id").get<std::string>(),
            .version = content.at("version").get<int>(),
            .archiveUrl = content.at("archiveUrl").get<std::string>(),
            .archiveSha256 = content.at("archiveSha256").get<std::string>()};
}

// Several jobs may write into the file at once.
void rememberLevel(const std::filesystem::path& versions, const CommunityLevel& level) {
    static std::mutex mutex;
    const std::lock_guard lock(mutex);
    std::filesystem::create_directories(versions.parent_path());
    InstalledVersions(versions).remember(level);
}

void rememberInstalled(const Json& request, std::span<const CommunityLevel> levels) {
    if (!request.contains("levelsFolder") || !request.contains("versions")) {
        return;
    }
    const std::filesystem::path levelsFolder = pathIn(request, "levelsFolder");
    for (const CommunityLevel& level : levels) {
        std::error_code failure;
        if (std::filesystem::exists(levelsFolder / communityFolderName(level), failure)) {
            rememberLevel(pathIn(request, "versions"), level);
        }
    }
}

}
