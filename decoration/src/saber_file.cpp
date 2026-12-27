#include "decoration/saber_file.hpp"

#include "binary_reader.hpp"

#include <algorithm>
#include <cmath>

namespace autochart {
namespace {

constexpr std::uint32_t saberMagic = 0x42534341; // "ACSB"
constexpr std::uint32_t saberVersion = 1;
constexpr std::uint8_t noTexture = 255;

constexpr std::uint32_t maxCorners = 30'000;
constexpr std::uint32_t maxIndices = 60'000;
constexpr std::uint32_t maxParts = 16;
constexpr std::uint32_t maxTextures = 4;
constexpr float maxGlow = 4;
// Further than any saber of the site reaches.
constexpr float maxReach = 2;

struct Header {
    std::uint32_t magic;
    std::uint32_t version;
    std::uint32_t fileBytes;
    std::uint32_t corners;
    std::uint32_t indices;
    std::uint32_t parts;
    std::uint32_t textures;
    std::uint32_t unused;
};

struct StoredPart {
    std::uint8_t role;
    std::uint8_t texture;
    std::uint16_t unused;
    std::array<std::uint8_t, 4> color;
    std::uint32_t firstIndex;
    std::uint32_t indexCount;
    float metalness;
    float roughness;
    float glow;
    std::uint32_t alsoUnused;
};

struct StoredTexture {
    std::uint32_t start;
    std::uint32_t bytes;
};

static_assert(sizeof(Header) == 32 && sizeof(StoredPart) == 32 && sizeof(SaberCorner) == 32);

void assertThat(bool condition) {
    if (!condition) {
        throw UserError("This saber's file is damaged");
    }
}

Header readHeader(BinaryReader& reader, std::size_t fileBytes) {
    const auto header = reader.read<Header>();
    assertThat(header.magic == saberMagic && header.fileBytes == fileBytes);
    if (header.version != saberVersion) {
        throw UserError("This saber needs a newer version of AutoChart");
    }
    assertThat(header.corners <= maxCorners && header.indices <= maxIndices && header.indices % 3 == 0);
    assertThat(header.parts <= maxParts && header.textures <= maxTextures);
    return header;
}

SaberPart readPart(const StoredPart& stored, const Header& header) {
    assertThat(stored.role <= static_cast<std::uint8_t>(SaberRole::Other));
    assertThat(stored.texture == noTexture || stored.texture < header.textures);
    assertThat(stored.firstIndex % 3 == 0 && stored.indexCount % 3 == 0);
    assertThat(stored.firstIndex <= header.indices && stored.indexCount <= header.indices - stored.firstIndex);
    assertThat(stored.metalness >= 0 && stored.metalness <= 1 && stored.roughness >= 0 && stored.roughness <= 1);
    assertThat(stored.glow >= 0 && stored.glow <= maxGlow);
    SaberPart part{
        .role = static_cast<SaberRole>(stored.role),
        .texture = std::nullopt,
        .color = {},
        .metalness = stored.metalness,
        .roughness = stored.roughness,
        .glow = stored.glow,
        .firstIndex = stored.firstIndex,
        .indexCount = stored.indexCount,
    };
    std::transform(stored.color.begin(), stored.color.begin() + 3, part.color.begin(),
                   [](std::uint8_t value) { return static_cast<float>(value) / 255; });
    if (stored.texture != noTexture) {
        part.texture = stored.texture;
    }
    return part;
}

bool isPlausible(const SaberCorner& corner) {
    const auto isNear = [](float value) { return std::abs(value) <= maxReach; };
    return std::ranges::all_of(corner.position, isNear) && std::ranges::all_of(corner.normal, isNear) &&
           std::ranges::all_of(corner.texturePlace, [](float value) { return std::isfinite(value); });
}

std::vector<unsigned char> textureFile(std::span<const unsigned char> file, const StoredTexture& texture, std::size_t firstStart) {
    assertThat(texture.start >= firstStart && texture.start <= file.size() && texture.bytes <= file.size() - texture.start);
    const auto content = file.subspan(texture.start, texture.bytes);
    return {content.begin(), content.end()};
}

}

SaberMesh readSaber(std::span<const unsigned char> file) {
    BinaryReader reader(file);
    const Header header = readHeader(reader, file.size());
    const auto parts = reader.readMany<StoredPart>(header.parts);
    const auto textures = reader.readMany<StoredTexture>(header.textures);

    SaberMesh mesh;
    mesh.corners = reader.readMany<SaberCorner>(header.corners);
    mesh.indices = reader.readMany<std::uint16_t>(header.indices);
    reader.align();
    assertThat(std::ranges::all_of(mesh.corners, isPlausible));
    assertThat(std::ranges::all_of(mesh.indices, [&](std::uint16_t index) { return index < header.corners; }));
    for (const StoredPart& part : parts) {
        mesh.parts.push_back(readPart(part, header));
    }
    for (const StoredTexture& texture : textures) {
        mesh.textures.push_back(textureFile(file, texture, reader.place()));
    }
    return mesh;
}

}
