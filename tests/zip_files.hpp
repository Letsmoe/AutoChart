#pragma once

#include <zlib.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

// Zips for the tests, also ones that lie about their content.

struct ZipFile {
    std::string name;
    std::string content;
    bool isDeflated = true;
    // What the directory says if it lies.
    std::optional<std::uint32_t> claimedBytes = std::nullopt;
};

inline void append(std::string& target, std::uint32_t number, int size) {
    for (int index = 0; index < size; index++) {
        target.push_back(static_cast<char>(number >> (8 * index)));
    }
}

inline std::string deflated(const std::string& content) {
    std::string packed(compressBound(content.size()) + 16, '\0');
    z_stream stream{};
    deflateInit2(&stream, Z_BEST_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(content.data()));
    stream.avail_in = static_cast<uInt>(content.size());
    stream.next_out = reinterpret_cast<Bytef*>(packed.data());
    stream.avail_out = static_cast<uInt>(packed.size());
    deflate(&stream, Z_FINISH);
    packed.resize(stream.total_out);
    deflateEnd(&stream);
    return packed;
}

// The fields that a file's own header and its entry in the directory share.
inline std::string sharedFields(const ZipFile& file, const std::string& packed) {
    std::string fields;
    append(fields, 20, 2);
    append(fields, 0, 2);
    append(fields, file.isDeflated ? 8 : 0, 2);
    append(fields, 0, 4);
    append(fields, crc32(0, reinterpret_cast<const Bytef*>(file.content.data()), static_cast<uInt>(file.content.size())), 4);
    append(fields, packed.size(), 4);
    append(fields, file.claimedBytes.value_or(file.content.size()), 4);
    append(fields, file.name.size(), 2);
    append(fields, 0, 2);
    return fields;
}

inline std::string zipOf(const std::vector<ZipFile>& files) {
    std::string archive;
    std::string directory;
    for (const ZipFile& file : files) {
        const std::string packed = file.isDeflated ? deflated(file.content) : file.content;
        const std::string fields = sharedFields(file, packed);
        append(directory, 0x02014b50, 4);
        append(directory, 20, 2);
        directory += fields;
        append(directory, 0, 10);
        append(directory, archive.size(), 4);
        directory += file.name;
        append(archive, 0x04034b50, 4);
        archive += fields + file.name + packed;
    }
    const std::size_t directoryStart = archive.size();
    archive += directory;
    append(archive, 0x06054b50, 4);
    append(archive, 0, 4);
    append(archive, files.size(), 2);
    append(archive, files.size(), 2);
    append(archive, directory.size(), 4);
    append(archive, directoryStart, 4);
    append(archive, 0, 2);
    return archive;
}
