#include "decoration/show_drawing.hpp"
#include "drawing_places.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace autochart {
namespace {

constexpr std::size_t phases = 256;
using Levels = std::array<float, phases>;

constexpr float glowStrength = 1.35f;
constexpr float coreStrength = 1.1f;
constexpr float lightWhiteness = 0.2f;
constexpr float lampWhiteness = 0.3f;
constexpr float glassStrength = 0.5f;

constexpr Rgb bodyColor{0.08f, 0.095f, 0.15f};
constexpr float bodyBrightness = 1.4f;

enum class Layer { Body, Haze, Glow, Core };

// The distance from an effect's place to the corner decides, so one table serves every moment.
Levels levelsOf(ShapeEffect effect) {
    Levels levels{};
    for (std::size_t phase = 0; phase < phases; phase++) {
        levels[phase] = shapeLevel(effect, static_cast<float>(phase) / phases, 0);
    }
    return levels;
}

const Levels& levelTable(ShapeEffect effect) {
    static const std::array<Levels, 3> tables{levelsOf(ShapeEffect::None), levelsOf(ShapeEffect::Sweep), levelsOf(ShapeEffect::Flow)};
    return tables.at(static_cast<std::size_t>(effect));
}

std::uint8_t byteOf(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255));
}

Color8 opaque(const Rgb& rgb) {
    return {byteOf(rgb[0]), byteOf(rgb[1]), byteOf(rgb[2]), 255};
}

// Light is painted as its pure colour, more or less transparent.
Color8 lightColor(const Rgb& light, const Rgb& hue, float strength) {
    const float brightest = brightestOf(light);
    if (brightest <= 0) {
        return {byteOf(hue[0]), byteOf(hue[1]), byteOf(hue[2]), 0};
    }
    return {byteOf(light[0] / brightest), byteOf(light[1] / brightest), byteOf(light[2] / brightest), byteOf(brightest * strength)};
}

// The part of a shape that a layer draws. Pieces have no core, so their haze is around the whole of them.
const ShapePart& partOf(const ShownCopy& copy, Layer layer, MeshDetail detail) {
    const ElementShape& shape = shapeOf(copy.kind, detail);
    switch (layer) {
        case Layer::Body:
            return shape.body;
        case Layer::Haze:
            if (isPiece(copy.kind)) {
                return shape.glow;
            }
            return shape.core;
        case Layer::Glow:
            return shape.glow;
        case Layer::Core:
            return shape.core;
    }
    return shape.glow;
}

bool hasLayer(const ShownCopy& copy, Layer layer, const DrawingDetail& detail) {
    return layer != Layer::Haze || (detail.hasHaze && isLit(copy.look));
}

constexpr std::array allLayers{Layer::Body, Layer::Haze, Layer::Glow, Layer::Core};

// Writes the places and colours of one copy.
class CopyPainter {
public:
    CopyPainter(const ShownCopy& copy, float share)
        : copy(copy), share(share), matrix(turnedToPlayer(copy.kind, copy.matrix)), away(fromEye(matrix)) {
        for (std::size_t channel = 0; channel < maxChannels; channel++) {
            const ChannelShine& shine = copy.channels[channel];
            levels[channel] = levelTable(shine.effect).data();
            if (shine.effect != ShapeEffect::None) {
                run[channel] = static_cast<std::uint8_t>(static_cast<int>(shine.run * phases) % static_cast<int>(phases));
            }
        }
        const Rgb first = copy.channels.front().rgb;
        const float brightest = std::max(brightestOf(first), 0.001f);
        hue = whitened({first[0] / brightest, first[1] / brightest, first[2] / brightest}, lightWhiteness);
        const Vector right = columnOf(matrix, 0);
        const Vector up = columnOf(matrix, 1);
        const Vector back = columnOf(matrix, 2);
        normals = {cross(up, back), cross(back, right), cross(right, up)};
    }

    void place(const ShapePart& part, Layer layer, Triple* target) const {
        Affine corners = matrix;
        const bool isAroundLines = layer == Layer::Haze && !isPiece(copy.kind);
        if (layer == Layer::Haze && !isAroundLines) {
            corners = widened(matrix);
        }
        for (const ShapeCorner& corner : part.corners) {
            Triple place = corner.position;
            if (isAroundLines) {
                place = besideLine(corner);
            }
            const auto [x, y, z] = applied(corners, place);
            *target++ = {x, y, -z};
        }
    }

    void paint(const ShapePart& part, Layer layer, Color8* target) const {
        for (const ShapeCorner& corner : part.corners) {
            *target++ = colorOf(corner, layer);
        }
    }

private:
    static Triple besideLine(const ShapeCorner& corner) {
        constexpr float step = hazeWidth / 127;
        return {corner.position[0] + step * static_cast<float>(corner.normal[0]),
                corner.position[1] + step * static_cast<float>(corner.normal[1]),
                corner.position[2] + step * static_cast<float>(corner.normal[2])};
    }

    Rgb lightAt(const ShapeCorner& corner) const {
        Rgb sum{};
        // A single channel lights both ends of a piece, so it stands in the second one as well.
        const std::size_t count = std::max<std::size_t>(copy.channelCount, 2);
        for (std::size_t channel = 0; channel < count; channel++) {
            const auto place = static_cast<std::uint8_t>(run[channel] - corner.phase);
            const float part = static_cast<float>(corner.paint[channel]) / 255 * levels[channel][place] * share;
            const Rgb& rgb = copy.channels[channel].rgb;
            sum[0] += rgb[0] * part;
            sum[1] += rgb[1] * part;
            sum[2] += rgb[2] * part;
        }
        return sum;
    }

    float shadeAt(const ShapeCorner& corner) const {
        Vector normal{};
        for (std::size_t axis = 0; axis < 3; axis++) {
            const double part = corner.normal[axis];
            normal = {normal[0] + normals[axis][0] * part, normal[1] + normals[axis][1] * part, normal[2] + normals[axis][2] * part};
        }
        return shadeOf(normal, away);
    }

    Color8 colorOf(const ShapeCorner& corner, Layer layer) const {
        if (layer == Layer::Body) {
            const float shade = shadeAt(corner) * bodyBrightness;
            return opaque({bodyColor[0] * shade, bodyColor[1] * shade, bodyColor[2] * shade});
        }
        const Rgb light = lightAt(corner);
        if (layer == Layer::Core) {
            return {255, 255, 255, byteOf(brightestOf(light) * coreStrength)};
        }
        if (layer == Layer::Haze) {
            return lightColor(light, hue, hazeStrength * copy.glow);
        }
        if (!isPiece(copy.kind)) {
            return lightColor(light, hue, glowStrength);
        }
        return pieceColor(corner, light);
    }

    Color8 pieceColor(const ShapeCorner& corner, const Rgb& light) const {
        if (copy.look == Look::Light) {
            return lightColor(whitened(light, lightWhiteness), hue, 1);
        }
        if (copy.look == Look::Lamp) {
            return opaque(whitened(light, lampWhiteness));
        }
        const float shade = shadeAt(corner);
        Color8 color = opaque({light[0] * shade, light[1] * shade, light[2] * shade});
        if (copy.look == Look::Glass) {
            color.alpha = byteOf(glassStrength);
        }
        return color;
    }

    const ShownCopy& copy;
    float share;
    Affine matrix;
    Vector away;
    // What the normals of its corners are multiplied by.
    std::array<Vector, 3> normals;
    Rgb hue;
    std::array<const float*, maxChannels> levels{};
    std::array<std::uint8_t, maxChannels> run{};
};

}

std::size_t PaintedCopies::cornersOf(const ShownCopy& copy, const DrawingDetail& detail) {
    std::size_t corners = 0;
    for (const Layer layer : allLayers) {
        if (hasLayer(copy, layer, detail)) {
            corners += partOf(copy, layer, detail.mesh).corners.size();
        }
    }
    return corners;
}

void PaintedCopies::paint(std::span<const ShownCopy> copies, std::span<const std::size_t> order, std::span<const float> shares,
                          const DrawingDetail& detail) {
    positionsChanged = false;
    colorsChanged = false;
    trianglesChanged = shownDetail != detail || !std::ranges::equal(order, shownOrder);
    if (trianglesChanged) {
        shownDetail = detail;
        arrange(copies, order);
    }
    for (Slot& slot : slots) {
        refresh(copies[slot.copy], shares[slot.copy], slot);
    }
}

void PaintedCopies::arrange(std::span<const ShownCopy> copies, std::span<const std::size_t> order) {
    shownOrder.assign(order.begin(), order.end());
    slots.clear();
    cornerIndices.clear();
    std::size_t corners = 0;
    for (const std::size_t index : order) {
        const std::size_t needed = cornersOf(copies[index], shownDetail);
        if (corners + needed > mostCorners) {
            continue;
        }
        slots.push_back({.copy = index, .firstCorner = corners});
        addTriangles(copies[index], corners);
        corners += needed;
    }
    // Never fewer, so that what the game still has fits its triangles.
    if (corners > cornerPositions.size()) {
        cornerPositions.resize(corners);
        cornerColors.resize(corners);
    }
}

void PaintedCopies::addTriangles(const ShownCopy& copy, std::size_t firstCorner) {
    for (const Layer layer : allLayers) {
        if (hasLayer(copy, layer, shownDetail)) {
            const ShapePart& part = partOf(copy, layer, shownDetail.mesh);
            addTriangles(part, firstCorner);
            firstCorner += part.corners.size();
        }
    }
}

void PaintedCopies::addTriangles(const ShapePart& part, std::size_t firstCorner) {
    for (const std::uint16_t index : part.indices) {
        cornerIndices.push_back(static_cast<std::uint32_t>(firstCorner) + index);
    }
}

void PaintedCopies::refresh(const ShownCopy& copy, float share, Slot& slot) {
    const bool hasMoved = slot.placeVersion != copy.placeVersion;
    // The shade of a surface depends on how it is turned.
    const bool isRepainted = hasMoved || slot.lightVersion != copy.lightVersion || slot.share != share;
    if (!isRepainted) {
        return;
    }
    slot.placeVersion = copy.placeVersion;
    slot.lightVersion = copy.lightVersion;
    slot.share = share;
    positionsChanged = positionsChanged || hasMoved;
    colorsChanged = true;
    const CopyPainter painter(copy, share);
    std::size_t corner = slot.firstCorner;
    for (const Layer layer : allLayers) {
        if (!hasLayer(copy, layer, shownDetail)) {
            continue;
        }
        const ShapePart& part = partOf(copy, layer, shownDetail.mesh);
        if (hasMoved) {
            painter.place(part, layer, cornerPositions.data() + corner);
        }
        painter.paint(part, layer, cornerColors.data() + corner);
        corner += part.corners.size();
    }
}

}
