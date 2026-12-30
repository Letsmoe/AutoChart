#include "decoration/show_file.hpp"

#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"

#include <fstream>
#include <iterator>
#include <optional>

namespace autochart {
namespace {

namespace fs = std::filesystem;

constexpr std::string_view beatmapEnding = ".dat";
constexpr std::string_view showEnding = ".elements.dat";

std::string lowerCase(std::string_view text) {
    std::string lower(text);
    for (char& letter : lower) {
        if (letter >= 'A' && letter <= 'Z') {
            letter = static_cast<char>(letter - 'A' + 'a');
        }
    }
    return lower;
}

// Without regard to case. Names come from files anybody can write, so they are only compared with what lies in the
// folder and never become a path themselves.
std::optional<fs::path> fileIn(const fs::path& folder, std::string_view name) {
    const std::string wanted = lowerCase(name);
    std::error_code failure;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder, failure)) {
        if (lowerCase(utf8Text(entry.path().filename())) == wanted && entry.is_regular_file(failure)) {
            return entry.path();
        }
    }
    return std::nullopt;
}

std::string readText(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

ShowFile readShowFile(const fs::path& path) {
    std::error_code failure;
    if (fs::file_size(path, failure) > mostShowBytes) {
        throw UserError("The light show of this level is too large");
    }
    return readShow(readText(path));
}

std::string_view withoutEnding(std::string_view beatmapFile) {
    if (lowerCase(beatmapFile).ends_with(beatmapEnding)) {
        beatmapFile.remove_suffix(beatmapEnding.size());
    }
    return beatmapFile;
}

std::optional<fs::path> showFileOf(const fs::path& levelFolder, std::string_view beatmap) {
    return fileIn(levelFolder, std::string(beatmap) + std::string(showEnding));
}

ElementShow showNamedBy(const SharedShow& shared, const fs::path& levelFolder) {
    if (!fileIn(levelFolder, shared.beatmap + std::string(beatmapEnding)).has_value()) {
        throw UserError("The light show of this level names a difficulty that does not exist");
    }
    const std::optional<fs::path> path = showFileOf(levelFolder, shared.beatmap);
    if (!path.has_value()) {
        throw UserError("The light show of this level names a difficulty without one");
    }
    ShowFile file = readShowFile(*path);
    if (ElementShow* show = std::get_if<ElementShow>(&file)) {
        return std::move(*show);
    }
    throw UserError("The light show of this level names a difficulty without one of its own");
}

}

ElementShow showOf(const fs::path& levelFolder, const std::string& beatmapFile) {
    const std::optional<fs::path> path = showFileOf(levelFolder, withoutEnding(beatmapFile));
    if (!path.has_value()) {
        return {};
    }
    ShowFile file = readShowFile(*path);
    if (const SharedShow* shared = std::get_if<SharedShow>(&file)) {
        return showNamedBy(*shared, levelFolder);
    }
    return std::move(std::get<ElementShow>(file));
}

std::string readLevelFile(const fs::path& levelFolder, std::string_view name) {
    const std::optional<fs::path> path = fileIn(levelFolder, name);
    if (!path.has_value()) {
        return {};
    }
    return readText(*path);
}

}
