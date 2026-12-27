#include "decoration/element_shapes.hpp"

#include "binary_reader.hpp"
#include "piece_meshes.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace autochart {
namespace {

constexpr std::uint32_t shapesMagic = 0x48534341; // "ACSH"
constexpr std::uint32_t shapesVersion = 1;
constexpr double sidesOfBox = 6;

static_assert(sizeof(ShapeCorner) == 20);

constexpr unsigned char shapesFile[] = {
#embed "../assets/elements.shapes"
};

ShapePart readPart(BinaryReader& reader) {
    const auto cornerCount = reader.read<std::uint32_t>();
    const auto indexCount = reader.read<std::uint32_t>();
    ShapePart part{
        .corners = reader.readMany<ShapeCorner>(cornerCount),
        .indices = reader.readMany<std::uint16_t>(indexCount),
    };
    reader.align();
    if (std::ranges::any_of(part.indices, [&](std::uint16_t index) { return index >= cornerCount; })) {
        throw UserError("The file is damaged");
    }
    return part;
}

ElementShape shapeOfPiece(std::size_t kind, MeshDetail detail) {
    if (kind == kindNamed("dot")) {
        return {.glow = softDot(detail), .core = {}, .body = {}};
    }
    if (kind == kindNamed("line")) {
        return {.glow = softLine(), .core = {}, .body = {}};
    }
    return {.glow = pieceMesh(kind, detail), .core = {}, .body = {}};
}

bool isClosed(std::size_t kind) {
    return kind == kindNamed("bar") || kind == kindNamed("box") || kind == kindNamed("sphere") || kind == kindNamed("cylinder") ||
           kind == kindNamed("capsule");
}

ShapePart plainPieceMesh(std::size_t kind, MeshDetail detail) {
    if (kind == kindNamed("dot")) {
        return twoSided(pieceMesh(kindNamed("disc"), MeshDetail::Coarse));
    }
    if (isClosed(kind)) {
        return pieceMesh(kind, detail);
    }
    return twoSided(pieceMesh(kind, detail));
}

// All pieces in both details, the coarse ones last.
template <typename Make>
auto allPieces(const Make& make) {
    std::vector<decltype(make(0, MeshDetail::Fine))> pieces;
    for (const MeshDetail detail : {MeshDetail::Fine, MeshDetail::Coarse}) {
        for (std::size_t kind = 0; kind < pieceKindCount; kind++) {
            pieces.push_back(make(kind, detail));
        }
    }
    return pieces;
}

std::size_t pieceIndex(std::size_t kind, MeshDetail detail) {
    return kind + pieceKindCount * static_cast<std::size_t>(detail);
}

double triangleArea(const Triple& first, const Triple& second, const Triple& third) {
    std::array<double, 3> a;
    std::array<double, 3> b;
    for (std::size_t axis = 0; axis < 3; axis++) {
        a.at(axis) = double{second.at(axis)} - first.at(axis);
        b.at(axis) = double{third.at(axis)} - first.at(axis);
    }
    return std::hypot(a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]) / 2;
}

// Square metres of light, each counted by how brightly it is painted.
double litArea(const ShapePart& part) {
    double area = 0;
    for (std::size_t index = 0; index < part.indices.size(); index += 3) {
        const std::array corners{&part.corners[part.indices[index]], &part.corners[part.indices[index + 1]],
                                 &part.corners[part.indices[index + 2]]};
        double paint = 0;
        for (const ShapeCorner* corner : corners) {
            paint += std::accumulate(corner->paint.begin(), corner->paint.end(), 0.0) / 255;
        }
        area += triangleArea(corners[0]->position, corners[1]->position, corners[2]->position) * paint / 3;
    }
    return area;
}

}

std::vector<ElementShape> readShapes(std::span<const unsigned char> file) {
    BinaryReader reader(file);
    const auto magic = reader.read<std::uint32_t>();
    const auto version = reader.read<std::uint32_t>();
    const auto count = reader.read<std::uint32_t>();
    if (magic != shapesMagic || version != shapesVersion || count != builtInKindCount) {
        throw UserError("The file is damaged");
    }
    std::vector<ElementShape> shapes(count);
    for (ElementShape& shape : shapes) {
        shape.glow = readPart(reader);
        shape.core = readPart(reader);
        shape.body = readPart(reader);
    }
    return shapes;
}

const ElementShape& shapeOf(std::size_t kind, MeshDetail detail) {
    static const std::vector<ElementShape> pieces = allPieces(shapeOfPiece);
    static const std::vector<ElementShape> shapes = readShapes(shapesFile);
    if (isPiece(kind)) {
        return pieces[pieceIndex(kind, detail)];
    }
    return shapes.at(kind);
}

const ShapePart& plainPiece(std::size_t kind, MeshDetail detail) {
    static const std::vector<ShapePart> pieces = allPieces(plainPieceMesh);
    return pieces.at(pieceIndex(kind, detail));
}

float lightSize(std::size_t kind) {
    static const std::vector<float> sizes = [] {
        std::vector<float> all;
        for (std::size_t shape = pieceKindCount; shape < builtInKindCount; shape++) {
            all.push_back(static_cast<float>(litArea(shapeOf(shape).glow) / sidesOfBox));
        }
        return all;
    }();
    if (kind < pieceKindCount || kind >= builtInKindCount) {
        return 1;
    }
    return sizes[kind - pieceKindCount];
}

}
