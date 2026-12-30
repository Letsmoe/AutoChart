#include "embedded_picture.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <optional>
#include <span>
#include <string_view>

namespace autochart::pc {
namespace {

using View = std::span<const unsigned char>;

constexpr std::size_t maxTagBytes = 32'000'000;
constexpr std::size_t id3HeaderBytes = 10;
constexpr std::size_t boxHeaderBytes = 8;
constexpr unsigned char flacPictureBlock = 6;

bool startsWith(View bytes, std::string_view text) {
    return bytes.size() >= text.size() && std::equal(text.begin(), text.end(), bytes.begin());
}

// The part of the bytes from a place on, empty if it lies behind their end.
View from(View bytes, std::size_t place) {
    return bytes.subspan(std::min(place, bytes.size()));
}

View upTo(View bytes, std::size_t count) {
    return bytes.first(std::min(count, bytes.size()));
}

// 0 if there are not enough bytes.
std::size_t bigEndian(View bytes, int byteCount, int bitsPerByte = 8) {
    if (bytes.size() < static_cast<std::size_t>(byteCount)) {
        return 0;
    }
    std::size_t value = 0;
    for (int index = 0; index < byteCount; index++) {
        value = value << bitsPerByte | bytes[index];
    }
    return value;
}

std::size_t littleEndian(View bytes) {
    if (bytes.size() < 4) {
        return 0;
    }
    return bytes[0] | bytes[1] << 8 | bytes[2] << 16 | static_cast<std::size_t>(bytes[3]) << 24;
}

Bytes readBytes(std::ifstream& file, std::uint64_t place, std::size_t count) {
    Bytes content(std::min(count, maxTagBytes));
    file.clear();
    file.seekg(static_cast<std::streamoff>(place));
    file.read(reinterpret_cast<char*>(content.data()), static_cast<std::streamsize>(content.size()));
    content.resize(static_cast<std::size_t>(file.gcount()));
    return content;
}

// ID3 puts a zero after every 0xFF in tags that are marked for it.
Bytes withoutPadding(View bytes) {
    Bytes plain;
    for (std::size_t index = 0; index < bytes.size(); index++) {
        const bool isPadding = index > 0 && bytes[index] == 0 && bytes[index - 1] == 0xFF;
        if (!isPadding) {
            plain.push_back(bytes[index]);
        }
    }
    return plain;
}

// Behind the text that ends with a zero, or with two in the encodings of two bytes a letter.
View behindText(View bytes, unsigned char encoding) {
    const std::size_t width = 1 + static_cast<std::size_t>(encoding == 1 || encoding == 2);
    for (std::size_t index = 0; index + width <= bytes.size(); index += width) {
        const View letter = bytes.subspan(index, width);
        if (std::ranges::all_of(letter, [](unsigned char part) { return part == 0; })) {
            return bytes.subspan(index + width);
        }
    }
    return {};
}

// A picture frame: encoding, kind of file, kind of picture, description, picture.
Bytes pictureOfFrame(View frame, bool hasShortFormat) {
    if (frame.size() < 6) {
        return {};
    }
    const unsigned char encoding = frame.front();
    View rest = from(frame, 4);
    if (!hasShortFormat) {
        rest = behindText(from(frame, 1), 0);
    }
    const View picture = behindText(from(rest, 1), encoding);
    return {picture.begin(), picture.end()};
}

struct Id3Layout {
    std::size_t nameBytes;
    std::size_t headerBytes;
    std::string_view pictureName;
    int bitsPerSizeByte;
};

Id3Layout layoutOf(int version) {
    if (version == 2) {
        return {.nameBytes = 3, .headerBytes = 6, .pictureName = "PIC", .bitsPerSizeByte = 8};
    }
    if (version == 3) {
        return {.nameBytes = 4, .headerBytes = 10, .pictureName = "APIC", .bitsPerSizeByte = 8};
    }
    return {.nameBytes = 4, .headerBytes = 10, .pictureName = "APIC", .bitsPerSizeByte = 7};
}

Bytes contentOfFrame(View frame, int version, unsigned char formatFlags) {
    constexpr unsigned char isPadded = 0x02;
    constexpr unsigned char hasLength = 0x01;
    if (version != 4) {
        return {frame.begin(), frame.end()};
    }
    View content = frame;
    if ((formatFlags & hasLength) != 0) {
        content = from(content, 4);
    }
    if ((formatFlags & isPadded) != 0) {
        return withoutPadding(content);
    }
    return {content.begin(), content.end()};
}

Bytes pictureOfFrames(View frames, int version) {
    const Id3Layout layout = layoutOf(version);
    while (frames.size() > layout.headerBytes && frames.front() != 0) {
        const std::size_t size = bigEndian(from(frames, layout.nameBytes), static_cast<int>(layout.nameBytes), layout.bitsPerSizeByte);
        const View content = upTo(from(frames, layout.headerBytes), size);
        if (startsWith(frames, layout.pictureName)) {
            return pictureOfFrame(contentOfFrame(content, version, frames[layout.headerBytes - 1]), version == 2);
        }
        frames = from(frames, layout.headerBytes + size);
    }
    return {};
}

Bytes id3Picture(std::ifstream& file, View start) {
    constexpr unsigned char isPadded = 0x80;
    constexpr unsigned char hasMoreHeader = 0x40;
    const int version = start[3];
    const unsigned char flags = start[5];
    Bytes tag = readBytes(file, id3HeaderBytes, bigEndian(from(start, 6), 4, 7));
    if (version < 4 && (flags & isPadded) != 0) {
        tag = withoutPadding(tag);
    }
    View frames = tag;
    if (version == 3 && (flags & hasMoreHeader) != 0) {
        frames = from(frames, 4 + bigEndian(frames, 4));
    }
    if (version == 4 && (flags & hasMoreHeader) != 0) {
        frames = from(frames, bigEndian(frames, 4, 7));
    }
    return pictureOfFrames(frames, version);
}

// Kind, then length and text of the format and the description, then four numbers, then the picture and its length.
Bytes pictureOfBlock(View block) {
    const std::size_t formatBytes = bigEndian(from(block, 4), 4);
    const View description = from(block, 8 + formatBytes);
    const View numbers = from(description, 4 + bigEndian(description, 4));
    const View picture = upTo(from(numbers, 20), bigEndian(from(numbers, 16), 4));
    return {picture.begin(), picture.end()};
}

Bytes flacPicture(std::ifstream& file) {
    std::uint64_t place = 4;
    bool isLast = false;
    while (!isLast) {
        const Bytes header = readBytes(file, place, 4);
        if (header.size() < 4) {
            return {};
        }
        const std::size_t size = bigEndian(from(header, 1), 3);
        isLast = (header.front() & 0x80) != 0;
        if ((header.front() & 0x7F) == flacPictureBlock) {
            return pictureOfBlock(readBytes(file, place + 4, size));
        }
        place += 4 + size;
    }
    return {};
}

int base64Value(unsigned char letter) {
    constexpr std::string_view letters = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const std::size_t place = letters.find(static_cast<char>(letter));
    if (place == std::string_view::npos) {
        return -1;
    }
    return static_cast<int>(place);
}

Bytes fromBase64(View text) {
    Bytes content;
    unsigned bits = 0;
    int bitCount = 0;
    for (unsigned char letter : text) {
        const int value = base64Value(letter);
        if (value < 0) {
            break;
        }
        bits = bits << 6 | static_cast<unsigned>(value);
        bitCount += 6;
        if (bitCount >= 8) {
            bitCount -= 8;
            content.push_back(static_cast<unsigned char>(bits >> bitCount));
        }
    }
    return content;
}

// The content of the second packet, which holds the comments. It may run over many pages.
Bytes vorbisComments(std::ifstream& file) {
    Bytes comments;
    std::uint64_t place = 0;
    int packet = 0;
    while (comments.size() < maxTagBytes) {
        const Bytes header = readBytes(file, place, 27);
        if (header.size() < 27 || !startsWith(header, "OggS")) {
            return comments;
        }
        const Bytes lengths = readBytes(file, place + 27, header[26]);
        place += 27 + lengths.size();
        for (unsigned char length : lengths) {
            if (packet == 1) {
                const Bytes part = readBytes(file, place, length);
                comments.insert(comments.end(), part.begin(), part.end());
            }
            place += length;
            packet += static_cast<int>(length < 255);
        }
        if (packet > 1) {
            return comments;
        }
    }
    return comments;
}

// The names of comments may be written in any case.
bool isNamed(View comment, std::string_view name) {
    return comment.size() > name.size() && comment[name.size()] == '=' &&
           std::equal(name.begin(), name.end(), comment.begin(), [](char expected, unsigned char letter) {
               return std::toupper(static_cast<unsigned char>(expected)) == std::toupper(letter);
           });
}

Bytes oggPicture(std::ifstream& file) {
    constexpr std::string_view name = "METADATA_BLOCK_PICTURE";
    const Bytes comments = vorbisComments(file);
    // The packet's name, then the maker's name with its length, then the number of comments.
    const View maker = from(comments, 7);
    View rest = from(maker, 4 + littleEndian(maker) + 4);
    while (rest.size() > 4) {
        const std::size_t length = littleEndian(rest);
        const View comment = upTo(from(rest, 4), length);
        if (isNamed(comment, name)) {
            return pictureOfBlock(fromBase64(from(comment, name.size() + 1)));
        }
        rest = from(rest, 4 + length);
    }
    return {};
}

struct Box {
    std::uint64_t start = 0;
    std::uint64_t end = 0;
};

// The box of this name among those that lie side by side in another one.
std::optional<Box> findBox(std::ifstream& file, const Box& outer, std::string_view name) {
    std::uint64_t place = outer.start;
    while (place + boxHeaderBytes <= outer.end) {
        const Bytes header = readBytes(file, place, 16);
        if (header.size() < boxHeaderBytes) {
            return std::nullopt;
        }
        std::uint64_t size = bigEndian(header, 4);
        std::uint64_t contentStart = place + boxHeaderBytes;
        if (size == 1) {
            size = bigEndian(from(header, 8), 8);
            contentStart = place + 16;
        }
        if (size < boxHeaderBytes) {
            return std::nullopt;
        }
        if (startsWith(from(header, 4), name)) {
            return Box{contentStart, std::min(outer.end, place + size)};
        }
        place += size;
    }
    return std::nullopt;
}

Bytes mp4Picture(std::ifstream& file, std::uint64_t fileBytes) {
    // The box "meta" begins with four bytes of its own, "data" with eight.
    constexpr std::uint64_t metaBytes = 4;
    constexpr std::uint64_t dataBytes = 8;
    std::optional<Box> box = Box{0, fileBytes};
    for (const std::string_view name : {"moov", "udta", "meta", "ilst", "covr", "data"}) {
        box = findBox(file, *box, name);
        if (!box) {
            return {};
        }
        if (name == "meta") {
            box->start += metaBytes;
        }
    }
    if (box->end <= box->start + dataBytes) {
        return {};
    }
    return readBytes(file, box->start + dataBytes, box->end - box->start - dataBytes);
}

}

Bytes embeddedPicture(const std::filesystem::path& song) {
    std::ifstream file(song, std::ios::binary);
    const Bytes start = readBytes(file, 0, 12);
    if (start.size() < 12) {
        return {};
    }
    if (startsWith(start, "ID3")) {
        return id3Picture(file, start);
    }
    if (startsWith(start, "fLaC")) {
        return flacPicture(file);
    }
    if (startsWith(start, "OggS")) {
        return oggPicture(file);
    }
    if (startsWith(from(start, 4), "ftyp")) {
        std::error_code failure;
        return mp4Picture(file, std::filesystem::file_size(song, failure));
    }
    return {};
}

}
