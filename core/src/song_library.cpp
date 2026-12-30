#include "autochart/song_library.hpp"

#include "autochart/level_writer.hpp"
#include "autochart/path_text.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <format>
#include <iterator>
#include <set>
#include <sstream>

namespace autochart {
namespace {

std::string lowerCase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char character) { return std::tolower(character); });
    return text;
}

bool isSongFile(const std::filesystem::path& path) {
    static const std::set<std::string> extensions{".mp3", ".ogg", ".egg", ".wav", ".m4a", ".aac", ".flac", ".opus", ".mp4"};
    return extensions.contains(lowerCase(utf8Text(path.extension())));
}

bool isHidden(const std::filesystem::path& path) {
    return utf8Text(path.filename()).starts_with(".");
}

void collectSongs(const std::filesystem::path& folder, std::vector<std::filesystem::path>& found) {
    std::error_code failure;
    std::filesystem::recursive_directory_iterator entry(folder, std::filesystem::directory_options::skip_permission_denied, failure);
    const std::filesystem::recursive_directory_iterator end;
    for (; !failure && entry != end; entry.increment(failure)) {
        std::error_code unreadable;
        if (!isHidden(entry->path()) && isSongFile(entry->path()) && entry->is_regular_file(unreadable)) {
            found.push_back(entry->path());
        }
    }
}

// FNV-1a: unlike std::hash it gives the same value in every build.
std::string shortHash(const std::string& text) {
    std::uint32_t hash = 2166136261u;
    for (unsigned char character : text) {
        hash = (hash ^ character) * 16777619u;
    }
    char digits[9];
    std::snprintf(digits, sizeof(digits), "%08x", static_cast<unsigned>(hash));
    return digits;
}

}

SongTitle songTitle(const std::filesystem::path& song) {
    return splitSongName(utf8Text(song.stem()));
}

SongTitle splitSongName(const std::string& name) {
    const std::size_t separator = name.find(" - ");
    if (separator == std::string::npos) {
        return SongTitle{name, ""};
    }
    return SongTitle{name.substr(separator + 3), name.substr(0, separator)};
}

std::vector<std::filesystem::path> findSongs(const std::vector<std::filesystem::path>& folders) {
    std::vector<std::filesystem::path> found;
    for (const std::filesystem::path& folder : folders) {
        collectSongs(folder, found);
    }
    std::sort(found.begin(), found.end(),
              [](const std::filesystem::path& first, const std::filesystem::path& second) { return first.filename() < second.filename(); });
    return found;
}

std::optional<std::filesystem::path> findSidecarCover(const std::filesystem::path& song) {
    for (const char* extension : {".jpg", ".jpeg", ".png"}) {
        std::filesystem::path candidate = song;
        candidate.replace_extension(extension);
        std::error_code failure;
        if (std::filesystem::is_regular_file(candidate, failure)) {
            return candidate;
        }
    }
    return std::nullopt;
}

bool matchesSearch(const std::filesystem::path& song, const std::string& query) {
    return missingWords(utf8Text(song.stem()), query) == 0;
}

int missingWords(const std::string& text, const std::string& query) {
    const std::string searched = lowerCase(text);
    std::istringstream words(lowerCase(query));
    return static_cast<int>(std::count_if(std::istream_iterator<std::string>(words), std::istream_iterator<std::string>(),
                                          [&](const std::string& word) { return searched.find(word) == std::string::npos; }));
}

std::string levelFolderName(const std::filesystem::path& song, const LevelSettings& settings) {
    const std::string name = utf8Text(song.stem());
    const std::string cleaned = sanitizedFileName(name);
    std::string folderName = "AutoChart " + cleaned;
    // Different songs may look the same once their names are cleaned and cut.
    if (cleaned != name) {
        folderName += " " + shortHash(name);
    }
    folderName += " " + std::string(difficultyName(settings.difficulty));
    if (settings.instantsPerSecond) {
        folderName += std::format(" {:.1f}", *settings.instantsPerSecond);
    }
    const std::string without = switchedOff(settings.extras);
    if (!without.empty()) {
        folderName += " without " + without;
    }
    if (settings.stage) {
        folderName += " on " + std::string(stageName(*settings.stage));
    }
    return folderName;
}

}
