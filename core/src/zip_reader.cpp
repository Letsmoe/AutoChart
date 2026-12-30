#include "zip_reader.hpp"

#include "autochart/errors.hpp"

#include <zlib.h>

#include <algorithm>

namespace autochart {
namespace {

constexpr std::size_t endBytes = 22;
constexpr std::size_t entryBytes = 46;
constexpr std::size_t fileHeaderBytes = 30;
constexpr std::size_t maxCommentBytes = 65535;

using Bytes = std::span<const std::byte>;

UserError damaged() {
    return UserError("The download is damaged. Try again");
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

// The zip's directory ends the file, but for a comment.
std::size_t findEnd(Bytes archive) {
    if (archive.size() < endBytes) {
        throw damaged();
    }
    const std::size_t last = archive.size() - endBytes;
    const std::size_t first = last - std::min(last, maxCommentBytes);
    for (std::size_t start = last + 1; start > first; start--) {
        if (numberAt(archive, start - 1, 4) == zipEndSignature) {
            return start - 1;
        }
    }
    throw damaged();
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

std::vector<std::byte> contentOf(Bytes packed, const ArchivedFile& file) {
    if (file.method == zipDeflatedMethod) {
        return inflated(packed, file.unpackedBytes);
    }
    if (file.method != zipStoredMethod || packed.size() != file.unpackedBytes) {
        throw damaged();
    }
    return {packed.begin(), packed.end()};
}

}

std::vector<ArchivedFile> listFiles(Bytes archive, std::size_t maxFileCount) {
    const std::size_t end = findEnd(archive);
    const std::size_t count = numberAt(archive, end + 10, 2);
    std::size_t start = numberAt(archive, end + 16, 4);
    if (count > maxFileCount) {
        throw damaged();
    }
    std::vector<ArchivedFile> files;
    for (std::size_t index = 0; index < count; index++) {
        if (numberAt(archive, start, 4) != zipEntrySignature) {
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

std::vector<std::byte> unpacked(Bytes archive, const ArchivedFile& file) {
    if (numberAt(archive, file.headerStart, 4) != zipFileSignature) {
        throw damaged();
    }
    const std::size_t nameBytes = numberAt(archive, file.headerStart + 26, 2);
    const std::size_t extraBytes = numberAt(archive, file.headerStart + 28, 2);
    std::vector<std::byte> content =
        contentOf(part(archive, file.headerStart + fileHeaderBytes + nameBytes + extraBytes, file.packedBytes), file);
    const uLong checksum = crc32(0, reinterpret_cast<const Bytef*>(content.data()), static_cast<uInt>(content.size()));
    if (checksum != file.checksum) {
        throw damaged();
    }
    return content;
}

}
