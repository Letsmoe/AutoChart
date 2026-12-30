#include "autochart/level_archive.hpp"

#include "autochart/errors.hpp"
#include "autochart/path_text.hpp"
#include "autochart/sha256.hpp"
#include "zip_reader.hpp"

#include <zlib.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <vector>

namespace autochart {
namespace {

// The site's own limits.
constexpr std::size_t maxUnpackedBytes = 120'000'000;
constexpr std::size_t maxFileCount = 64;
constexpr std::size_t maxNameBytes = 120;

constexpr int zipVersion = 20;
// 1 January 1980, the first day a zip can name.
constexpr std::uint32_t zipDate = 0x21;

using Bytes = std::span<const std::byte>;

std::string lowerCase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char character) { return std::tolower(character); });
    return text;
}

// Names without folders cannot lead out of the level's own.
bool isLevelFileName(const std::string& name) {
    static const std::set<std::string> extensions{".dat", ".json", ".egg", ".ogg", ".jpg", ".jpeg", ".png"};
    const bool hasBadCharacter = std::any_of(name.begin(), name.end(), [](unsigned char character) {
        return character < 0x20 || character == '/' || character == '\\' || character == ':';
    });
    if (hasBadCharacter || name.empty() || name.size() > maxNameBytes || name.front() == '.') {
        return false;
    }
    return extensions.contains(lowerCase(utf8Text(utf8Path(name).extension())));
}

void checkFiles(const std::vector<ArchivedFile>& files) {
    std::size_t totalBytes = 0;
    bool hasInfo = false;
    for (const ArchivedFile& file : files) {
        if (!isLevelFileName(file.name)) {
            throw UserError("The level holds files it should not have");
        }
        totalBytes += file.unpackedBytes;
        hasInfo = hasInfo || lowerCase(file.name) == "info.dat";
    }
    if (!hasInfo || totalBytes > maxUnpackedBytes) {
        throw UserError("The downloaded level is damaged");
    }
}

void unpackFile(Bytes archive, const ArchivedFile& file, const std::filesystem::path& folder) {
    const std::vector<std::byte> content = unpacked(archive, file);
    std::ofstream output(folder / utf8Path(file.name), std::ios::binary);
    output.write(reinterpret_cast<const char*>(content.data()), static_cast<std::streamsize>(content.size()));
    output.close();
    if (!output) {
        throw UserError("Could not save it. Is the storage full?");
    }
}

std::string readContent(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::string content{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    if (!file) {
        throw UserError("A level's file could not be read");
    }
    return content;
}

bool isSongName(const std::filesystem::path& file) {
    const std::string extension = lowerCase(utf8Text(file.extension()));
    return extension == ".egg" || extension == ".ogg";
}

// Little-endian.
void appendNumber(std::string& bytes, std::uint32_t number, int size) {
    for (int index = 0; index < size; index++) {
        bytes.push_back(static_cast<char>((number >> (8 * index)) & 0xff));
    }
}

std::string deflated(const std::string& content) {
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        throw UserError("The level could not be packed");
    }
    std::string packed(deflateBound(&stream, static_cast<uLong>(content.size())), '\0');
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(content.data()));
    stream.avail_in = static_cast<uInt>(content.size());
    stream.next_out = reinterpret_cast<Bytef*>(packed.data());
    stream.avail_out = static_cast<uInt>(packed.size());
    const int result = deflate(&stream, Z_FINISH);
    packed.resize(stream.total_out);
    deflateEnd(&stream);
    if (result != Z_STREAM_END) {
        throw UserError("The level could not be packed");
    }
    return packed;
}

struct PackedFile {
    std::string name;
    std::string data;
    int method = zipStoredMethod;
    std::uint32_t checksum = 0;
    std::size_t unpackedBytes = 0;
};

PackedFile packedFile(const std::filesystem::path& path) {
    std::string content = readContent(path);
    PackedFile file{
        .name = utf8Text(path.filename()),
        .data = "",
        .method = zipStoredMethod,
        .checksum = static_cast<std::uint32_t>(crc32(0, reinterpret_cast<const Bytef*>(content.data()), static_cast<uInt>(content.size()))),
        .unpackedBytes = content.size(),
    };
    const std::string extension = lowerCase(utf8Text(path.extension()));
    // Songs and pictures are compressed already.
    if (extension == ".dat" || extension == ".json") {
        file.method = zipDeflatedMethod;
        file.data = deflated(content);
        return file;
    }
    file.data = std::move(content);
    return file;
}

// What the local header and the directory's entry have in common.
void appendDetails(std::string& bytes, const PackedFile& file) {
    appendNumber(bytes, zipVersion, 2);
    appendNumber(bytes, 0, 2);
    appendNumber(bytes, file.method, 2);
    appendNumber(bytes, 0, 2);
    appendNumber(bytes, zipDate, 2);
    appendNumber(bytes, file.checksum, 4);
    appendNumber(bytes, static_cast<std::uint32_t>(file.data.size()), 4);
    appendNumber(bytes, static_cast<std::uint32_t>(file.unpackedBytes), 4);
    appendNumber(bytes, static_cast<std::uint32_t>(file.name.size()), 2);
    appendNumber(bytes, 0, 2);
}

void appendFile(std::string& archive, std::string& directory, const PackedFile& file) {
    appendNumber(directory, zipEntrySignature, 4);
    appendNumber(directory, zipVersion, 2);
    appendDetails(directory, file);
    // Comment, disk and attributes.
    appendNumber(directory, 0, 2);
    appendNumber(directory, 0, 2);
    appendNumber(directory, 0, 2);
    appendNumber(directory, 0, 4);
    appendNumber(directory, static_cast<std::uint32_t>(archive.size()), 4);
    directory += file.name;

    appendNumber(archive, zipFileSignature, 4);
    appendDetails(archive, file);
    archive += file.name;
    archive += file.data;
}

}

std::vector<std::filesystem::path> levelFiles(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> files;
    std::error_code failure;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, failure)) {
        if (entry.is_regular_file() && isLevelFileName(utf8Text(entry.path().filename()))) {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::string packLevel(const std::filesystem::path& folder) {
    std::string archive;
    std::string directory;
    const std::vector<std::filesystem::path> files = levelFiles(folder);
    for (const std::filesystem::path& file : files) {
        appendFile(archive, directory, packedFile(file));
    }
    const auto directoryStart = static_cast<std::uint32_t>(archive.size());
    archive += directory;
    appendNumber(archive, zipEndSignature, 4);
    appendNumber(archive, 0, 4);
    appendNumber(archive, static_cast<std::uint32_t>(files.size()), 2);
    appendNumber(archive, static_cast<std::uint32_t>(files.size()), 2);
    appendNumber(archive, static_cast<std::uint32_t>(directory.size()), 4);
    appendNumber(archive, directoryStart, 4);
    appendNumber(archive, 0, 2);
    return archive;
}

std::string levelContentHash(const std::filesystem::path& folder) {
    std::string description;
    for (const std::filesystem::path& file : levelFiles(folder)) {
        std::string content;
        if (isSongName(file)) {
            content = std::to_string(std::filesystem::file_size(file));
        } else {
            content = readContent(file);
        }
        description += utf8Text(file.filename()) + " " + sha256(std::as_bytes(std::span(content))) + "\n";
    }
    return sha256(std::as_bytes(std::span(description)));
}

void unpackLevel(std::span<const std::byte> archive, const std::filesystem::path& folder) {
    const std::vector<ArchivedFile> files = listFiles(archive, maxFileCount);
    checkFiles(files);
    std::filesystem::create_directories(folder);
    for (const ArchivedFile& file : files) {
        unpackFile(archive, file, folder);
    }
}

}
