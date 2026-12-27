#pragma once

#include "decoration/corner_color.hpp"
#include "decoration/element_shapes.hpp"
#include "decoration/flash_guard.hpp"

namespace autochart {

// What a drawing leaves out while the headset cannot keep up, in this order.
struct DrawingDetail {
    bool hasHaze = true;
    MeshDetail mesh = MeshDetail::Fine;
    // The rest are those that look smallest.
    float keptShare = 1;

    bool operator==(const DrawingDetail&) const = default;
};

// Column by column, as the game has them. Places are the game's: z points away from the player.
using InstanceMatrix = std::array<float, 16>;
// Red, green, blue and strength.
using InstanceColor = std::array<float, 4>;

// Shines through what is behind it, or hides it.
enum class InstanceMaterial : std::uint8_t { Light, Opaque };

// Pieces that take one call to draw, because they only differ in their places and colours.
struct InstanceBatch {
    // Which plainPiece() they are. Its corners have to be mirrored along z for the game.
    std::size_t kind = 0;
    InstanceMaterial material = InstanceMaterial::Light;
    std::vector<InstanceMatrix> matrices;
    std::vector<InstanceColor> colors;
};

// Copies whose corners have colours of their own, as one mesh. Its triangles stand in the order in which they have
// to be painted over each other: the furthest copy first.
class PaintedCopies {
public:
    // Copies beyond mostCorners are not drawn.
    explicit PaintedCopies(std::size_t mostCorners) : mostCorners(mostCorners) {}

    // Gets the copies to draw, the furthest one first, and by copy what the flash limit leaves of its light.
    void paint(std::span<const ShownCopy> copies, std::span<const std::size_t> order, std::span<const float> shares,
               const DrawingDetail& detail);

    const std::vector<Triple>& positions() const {
        return cornerPositions;
    }
    const std::vector<Color8>& colors() const {
        return cornerColors;
    }
    // Three to a triangle.
    const std::vector<std::uint32_t>& triangles() const {
        return cornerIndices;
    }
    // What the last paint() changed.
    bool hasNewPositions() const {
        return positionsChanged;
    }
    bool hasNewColors() const {
        return colorsChanged;
    }
    bool hasNewTriangles() const {
        return trianglesChanged;
    }

    static std::size_t cornersOf(const ShownCopy& copy, const DrawingDetail& detail);

private:
    // What the corners of a copy show.
    struct Slot {
        std::size_t copy = 0;
        std::size_t firstCorner = 0;
        std::uint32_t placeVersion = 0;
        std::uint32_t lightVersion = 0;
        float share = 0;
    };

    void arrange(std::span<const ShownCopy> copies, std::span<const std::size_t> order);
    void addTriangles(const ShownCopy& copy, std::size_t firstCorner);
    void addTriangles(const ShapePart& part, std::size_t firstCorner);
    void refresh(const ShownCopy& copy, float share, Slot& slot);

    std::size_t mostCorners;
    std::vector<Slot> slots;
    std::vector<std::size_t> shownOrder;
    DrawingDetail shownDetail;
    std::vector<Triple> cornerPositions;
    std::vector<Color8> cornerColors;
    std::vector<std::uint32_t> cornerIndices;
    bool positionsChanged = false;
    bool colorsChanged = false;
    bool trianglesChanged = false;
};

// Everything a show has to draw at a moment, after the flash limit.
class ShowDrawing {
public:
    struct Options {
        // Whether the game can draw instances. Without them everything is painted.
        bool hasInstances = true;
        std::size_t mostPaintedCorners = 200'000;
    };

    explicit ShowDrawing(const Options& options);

    void draw(const ShowScene& scene, const FlashLimit& limit, const DrawingDetail& detail);

    std::span<const InstanceBatch> batches() const {
        return instanceBatches;
    }
    const PaintedCopies& painted() const {
        return paintedCopies;
    }
    // Copies that are there but were left out by the last draw().
    std::size_t omittedCopies() const {
        return omitted;
    }

private:
    // The others are in no batch.
    bool isInstanced(const ShownCopy& copy) const;
    float smallestKept(std::span<const ShownCopy> copies, float keptShare);
    void addInstances(const ShownCopy& copy, float share, const DrawingDetail& detail);
    void addFaces(const ShownCopy& copy, const Rgb& rgb);
    void addFace(const Affine& box, std::size_t axis, double side, const Rgb& rgb);
    void addInstance(std::size_t kind, InstanceMaterial material, const Affine& matrix, const InstanceColor& color);
    void paintRest(const ShowScene& scene, const FlashLimit& limit, DrawingDetail detail);
    void keepLargest(std::span<const ShownCopy> copies, const DrawingDetail& detail);
    void sortPainted(std::span<const ShownCopy> copies);

    Options options;
    std::vector<InstanceBatch> instanceBatches;
    PaintedCopies paintedCopies;
    std::size_t omitted = 0;
    // By copy: how large it looks to the player, and how far away it is.
    std::vector<float> sizes;
    std::vector<float> distances;
    std::vector<float> sortedSizes;
    // The copies to paint, the furthest one first.
    std::vector<std::size_t> paintedOrder;
    std::vector<std::size_t> unsorted;
    std::vector<std::size_t> lastUnsorted;
    std::size_t framesSinceSorting = 0;
};

}
