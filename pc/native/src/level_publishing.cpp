#include "level_publishing.hpp"

#include "autochart/errors.hpp"
#include "autochart/level_writer.hpp"

namespace autochart::pc {
namespace {

constexpr const char* infoFileName = "Info.dat";

// On the drive of the levels, in a folder that the game does not take for a level until it has its name.
std::filesystem::path copyBeside(const std::filesystem::path& folder, const std::filesystem::path& levelsRoot) {
    // The folder with the levels may itself be a link to the other drive.
    const std::filesystem::path copy = std::filesystem::canonical(levelsRoot).parent_path() / "AutoChart unfinished";
    std::filesystem::remove_all(copy);
    std::filesystem::copy(folder, copy);
    std::filesystem::remove_all(folder);
    return copy;
}

}

std::filesystem::path publishLevelAnywhere(const std::filesystem::path& temporaryFolder, const std::filesystem::path& levelsRoot,
                                           const std::string& baseName) {
    if (!std::filesystem::exists(temporaryFolder / infoFileName)) {
        throw UserError("The level is incomplete.");
    }
    try {
        return publishLevel(temporaryFolder, levelsRoot, baseName);
    } catch (const std::filesystem::filesystem_error&) {
        // A folder cannot be renamed onto another drive.
    }
    try {
        return publishLevel(copyBeside(temporaryFolder, levelsRoot), levelsRoot, baseName);
    } catch (const std::filesystem::filesystem_error&) {
        throw UserError("The level could not be saved among the game's levels.");
    }
}

}
