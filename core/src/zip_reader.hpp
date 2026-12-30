#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace autochart {

inline constexpr std::uint32_t zipEndSignature = 0x06054b50;
inline constexpr std::uint32_t zipEntrySignature = 0x02014b50;
inline constexpr std::uint32_t zipFileSignature = 0x04034b50;

inline constexpr int zipStoredMethod = 0;
inline constexpr int zipDeflatedMethod = 8;

struct ArchivedFile {
    std::string name;
    int method = zipStoredMethod;
    std::uint32_t checksum = 0;
    std::size_t packedBytes = 0;
    std::size_t unpackedBytes = 0;
    std::size_t headerStart = 0;
};

// What the zip's directory names. Throws UserError for a damaged one, or one with more files than allowed.
std::vector<ArchivedFile> listFiles(std::span<const std::byte> archive, std::size_t maxFileCount);

// Throws UserError unless the content is what the directory says.
std::vector<std::byte> unpacked(std::span<const std::byte> archive, const ArchivedFile& file);

}
