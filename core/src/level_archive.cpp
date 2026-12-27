#include "autochart/level_archive.hpp"

#include "autochart/errors.hpp"
#include "autochart/sha256.hpp"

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

constexpr std::uint32_t endSignature = 0x06054b50;
constexpr std::uint32_t entrySignature = 0x02014b50;
constexpr std::uint32_t fileSignature = 0x04034b50;
constexpr std::size_t endBytes = 22;
constexpr std::size_t entryBytes = 46;
constexpr std::size_t fileHeaderBytes = 30;
constexpr std::size_t maxCommentBytes = 65535;

constexpr int zipVersion = 20;
// 1 January 1980, the first day a zip can name.
constexpr std::uint32_t zipDate = 0x21;

constexpr int storedMethod = 0;
constexpr int deflatedMethod = 8;

using Bytes = std::span<const std::byte>;

UserError damaged() {
    return UserError("The downloaded level is damaged");
}

Bytes part(Bytes bytes, std::size_t start, std::size_t count) {
    if (start > bytes.size() || count > bytes.size() - start) {
        throw damaged();
    }
    return bytes.subspan(start, count);
}

// Little-endian.
std::uint32_t numberAt(Bytes bytes, std::size_t start, std::size_t size) {
    std::uint32_t number = 0;
    const Bytes digits = part(bytes, start, size);
    for (std::size_t index = 0; index < size; index++) {
        number |= std::to_integer<std::uint32_t>(digits[index]) << (8 * index);
    }
    return number;
}

struct ArchivedFile {
    std::string name;
    int method = storedMethod;
    std::uint32_t checksum = 0;
    std::size_t packedBytes = 0;
    std::size_t unpackedBytes = 0;
    std::size_t headerStart = 0;
};

// The zip's directory ends the file, but for a comment.
std::size_t findEnd(Bytes archive) {
    if (archive.size() < endBytes) {
        throw damaged();
    }
    const std::size_t last = archive.size() - endBytes;
    const std::size_t first = last - std::min(last, maxCommentBytes);
    for (std::size_t start = last + 1; start > first; start--) {
        if (numberAt(archive, start - 1, 4) == endSignature) {
            return start - 1;
        }
    }
    throw damaged();
}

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
    return extensions.contains(lowerCase(std::filesystem::path(name).extension().string()));
}

std::vector<ArchivedFile> listFiles(Bytes archive) {
    const std::size_t end = findEnd(archive);
    const std::size_t count = numberAt(archive, end + 10, 2);
    std::size_t start = numberAt(archive, end + 16, 4);
    if (count > maxFileCount) {
        throw damaged();
    }
    std::vector<ArchivedFile> files;
    for (std::size_t index = 0; index < count; index++) {
        if (numberAt(archive, start, 4) != entrySignature) {
            throw damaged();
        }
        const std::size_t nameBytes = numberAt(archive, start + 28, 2);
        const Bytes name = part(archive, start + entryBytes, nameBytes);
        files.push_back({
            .name = std::string(reinterpret_cast<const char*>(name.data()), name.size()),
            .method = static_cast<int>(numberAt(archive, start + 10, 2)),
            .checksum = numberAt(archive, start + 16, 4),
            .packedBytes = numberAt(archive, start + 20, 4),
            .unpackedBytes = numberAt(archive, start + 24, 4),
            .headerStart = numberAt(archive, start + 42, 4),
        });
        start += entryBytes + nameBytes + numberAt(archive, start + 30, 2) + numberAt(archive, start + 32, 2);
    }
    return files;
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
        throw damaged();
    }
}

std::vector<std::byte> inflated(Bytes packed, std::size_t unpackedBytes) {
    // One byte more than expected tells when the content is longer than the directory says.
    std::vector<std::byte> content(unpackedBytes + 1);
    z_stream stream{};
    if (inflateInit2(&stream, -MAX_WBITS) != Z_OK) {
        throw damaged();
    }
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<std::byte*>(packed.data()));
    stream.avail_in = static_cast<uInt>(packed.size());
    stream.next_out = reinterpret_cast<Bytef*>(content.data());
    stream.avail_out = static_cast<uInt>(content.size());
    const int result = inflate(&stream, Z_FINISH);
    const std::size_t written = stream.total_out;
    inflateEnd(&stream);
    if (result != Z_STREAM_END || written != unpackedBytes) {
        throw damaged();
    }
    content.resize(unpackedBytes);
    return content;
}

std::vector<std::byte> unpacked(Bytes archive, const ArchivedFile& file) {
    if (numberAt(archive, file.headerStart, 4) != fileSignature) {
        throw damaged();
    }
    const std::size_t nameBytes = numberAt(archive, file.headerStart + 26, 2);
    const std::size_t extraBytes = numberAt(archive, file.headerStart + 28, 2);
    const Bytes packed = part(archive, file.headerStart + fileHeaderBytes + nameBytes + extraBytes, file.packedBytes);
    if (file.method == deflatedMethod) {
        return inflated(packed, file.unpackedBytes);
    }
    if (file.method != storedMethod || packed.size() != file.unpackedBytes) {
        throw damaged();
    }
    return {packed.begin(), packed.end()};
}

void unpackFile(Bytes archive, const ArchivedFile& file, const std::filesystem::path& folder) {
    const std::vector<std::byte> content = unpacked(archive, file);
    const uLong checksum = crc32(0, reinterpret_cast<const Bytef*>(content.data()), static_cast<uInt>(content.size()));
    if (checksum != file.checksum) {
        throw damaged();
    }
    std::ofstream output(folder / file.name, std::ios::binary);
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
    const std::string extension = lowerCase(file.extension().string());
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
    int method = storedMethod;
    std::uint32_t checksum = 0;
    std::size_t unpackedBytes = 0;
};

PackedFile packedFile(const std::filesystem::path& path) {
    std::string content = readContent(path);
    PackedFile file{
        .name = path.filename().string(),
        .data = "",
        .method = storedMethod,
        .checksum = static_cast<std::uint32_t>(crc32(0, reinterpret_cast<const Bytef*>(content.data()), static_cast<uInt>(content.size()))),
        .unpackedBytes = content.size(),
    };
    const std::string extension = lowerCase(path.extension().string());
    // Songs and pictures are compressed already.
    if (extension == ".dat" || extension == ".json") {
        file.method = deflatedMethod;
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
    appendNumber(directory, entrySignature, 4);
    appendNumber(directory, zipVersion, 2);
    appendDetails(directory, file);
    // Comment, disk and attributes.
    appendNumber(directory, 0, 2);
    appendNumber(directory, 0, 2);
    appendNumber(directory, 0, 2);
    appendNumber(directory, 0, 4);
    appendNumber(directory, static_cast<std::uint32_t>(archive.size()), 4);
    directory += file.name;

    appendNumber(archive, fileSignature, 4);
    appendDetails(archive, file);
    archive += file.name;
    archive += file.data;
}

}

std::vector<std::filesystem::path> levelFiles(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> files;
    std::error_code failure;
    for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(folder, failure)) {
        if (entry.is_regular_file() && isLevelFileName(entry.path().filename().string())) {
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
    appendNumber(archive, endSignature, 4);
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
        description += file.filename().string() + " " + sha256(std::as_bytes(std::span(content))) + "\n";
    }
    return sha256(std::as_bytes(std::span(description)));
}

void unpackLevel(std::span<const std::byte> archive, const std::filesystem::path& folder) {
    const std::vector<ArchivedFile> files = listFiles(archive);
    checkFiles(files);
    std::filesystem::create_directories(folder);
    for (const ArchivedFile& file : files) {
        unpackFile(archive, file, folder);
    }
}

}
