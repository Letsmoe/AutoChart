#include "piece_meshes.hpp"

#include <cmath>
#include <numbers>

namespace autochart {
namespace {

constexpr float half = 0.5f;
constexpr float fullTurn = 2 * std::numbers::pi_v<float>;
constexpr float quarterTurn = fullTurn / 4;
// Of an arc and a corner.
constexpr float bandWidth = 0.04f;
// How far from its middle a dot or a line shines fully, compared to its edge.
constexpr float softShare = 0.45f;

struct Corner {
    Triple place;
    Triple normal;
    // From 0 at the end the first channel lights to 1.
    float share;
    float brightness = 1;
};

struct Direction {
    float x;
    float y;
};

// Of a circle in the picture, clockwise from the top.
Direction directionAt(float share) {
    return {.x = std::sin(share * fullTurn), .y = std::cos(share * fullTurn)};
}

float shareAt(int index, int count) {
    return static_cast<float>(index) / static_cast<float>(count);
}

float upwards(const Triple& place) {
    return place[1] + half;
}

std::int8_t normalByte(float number) {
    return static_cast<std::int8_t>(std::lround(number * 127));
}

std::uint8_t paintByte(float number) {
    return static_cast<std::uint8_t>(std::lround(number * 255));
}

class PieceBuilder {
public:
    // Corners in the order around a flat face.
    void face(const std::vector<Corner>& corners) {
        const std::size_t first = part.corners.size();
        std::ranges::for_each(corners, [&](const Corner& corner) { add(corner); });
        for (std::size_t index = 2; index < corners.size(); index++) {
            triangle(first, first + index - 1, first + index);
        }
    }

    void flat(const std::vector<Triple>& places, const Triple& normal) {
        std::vector<Corner> corners;
        for (const Triple& place : places) {
            corners.push_back({.place = place, .normal = normal, .share = upwards(place)});
        }
        face(corners);
    }

    // Rows of as many corners each, every row joined to the one before.
    void rows(const std::vector<std::vector<Corner>>& list) {
        std::size_t start = part.corners.size();
        for (const std::vector<Corner>& row : list) {
            std::ranges::for_each(row, [&](const Corner& corner) { add(corner); });
        }
        for (std::size_t row = 1; row < list.size(); row++) {
            join(start, list[row].size());
            start += list[row].size();
        }
    }

    // Around the y axis: distance from it, height and normal of each row, from the lowest one on.
    struct Outline {
        float radius;
        float height;
        float outwards;
        float up;
    };

    void turned(int columns, const std::vector<Outline>& outline) {
        std::vector<std::vector<Corner>> list;
        for (const Outline& row : outline) {
            list.push_back(around(columns, row));
        }
        rows(list);
    }

    ShapePart part;

private:
    static std::vector<Corner> around(int columns, const Outline& row) {
        std::vector<Corner> corners;
        for (int column = 0; column <= columns; column++) {
            const auto [x, z] = directionAt(shareAt(column, columns));
            const Triple place{x * row.radius, row.height, z * row.radius};
            corners.push_back({.place = place, .normal = {x * row.outwards, row.up, z * row.outwards}, .share = upwards(place)});
        }
        return corners;
    }

    void add(const Corner& corner) {
        const auto [x, y, z] = corner.normal;
        part.corners.push_back({
            .position = corner.place,
            .normal = {normalByte(x), normalByte(y), normalByte(z)},
            .phase = static_cast<std::uint8_t>(std::lround(corner.share * 256) % 256),
            .paint = {paintByte((1 - corner.share) * corner.brightness), paintByte(corner.share * corner.brightness), 0},
        });
    }

    void triangle(std::size_t first, std::size_t second, std::size_t third) {
        for (const std::size_t corner : {first, second, third}) {
            part.indices.push_back(static_cast<std::uint16_t>(corner));
        }
    }

    void join(std::size_t start, std::size_t count) {
        for (std::size_t index = start; index + 1 < start + count; index++) {
            triangle(index, index + 1, index + count);
            triangle(index + 1, index + count + 1, index + count);
        }
    }
};

using Outline = PieceBuilder::Outline;

int counted(MeshDetail detail, int fine, int coarse) {
    if (detail == MeshDetail::Coarse) {
        return coarse;
    }
    return fine;
}

void addPlate(PieceBuilder& builder) {
    builder.flat({{-half, -half, 0}, {half, -half, 0}, {half, half, 0}, {-half, half, 0}}, {0, 0, 1});
}

// Its near end counts as the lower one.
void addFloor(PieceBuilder& builder) {
    const Triple up{0, 1, 0};
    builder.face({{.place = {-half, 0, half}, .normal = up, .share = 0},
                  {.place = {half, 0, half}, .normal = up, .share = 0},
                  {.place = {half, 0, -half}, .normal = up, .share = 1},
                  {.place = {-half, 0, -half}, .normal = up, .share = 1}});
}

void addDisc(PieceBuilder& builder, int corners) {
    std::vector<Triple> places;
    for (int corner = 0; corner < corners; corner++) {
        const auto [x, y] = directionAt(-shareAt(corner, corners));
        places.push_back({x * half, y * half, 0});
    }
    builder.flat(places, {0, 0, 1});
}

void addBox(PieceBuilder& builder) {
    for (const float side : {-1.0f, 1.0f}) {
        const float depth = side * half;
        const float left = -side * half;
        const float right = side * half;
        builder.flat({{left, -half, depth}, {right, -half, depth}, {right, half, depth}, {left, half, depth}}, {0, 0, side});
        builder.flat({{depth, -half, right}, {depth, -half, left}, {depth, half, left}, {depth, half, right}}, {side, 0, 0});
        builder.flat({{left, depth, half}, {right, depth, half}, {right, depth, -half}, {left, depth, -half}}, {0, side, 0});
    }
}

// A half ball, or a whole one, as high as wanted.
void addDome(std::vector<Outline>& outline, float from, float to, int rows, float height, float middle) {
    for (int row = 0; row <= rows; row++) {
        const float angle = from + (to - from) * shareAt(row, rows);
        const float outwards = std::cos(angle);
        const float up = std::sin(angle);
        const float length = std::hypot(outwards * height, up * half);
        outline.push_back(
            {.radius = half * outwards, .height = middle + height * up, .outwards = outwards * height / length, .up = up * half / length});
    }
}

void addSphere(PieceBuilder& builder, int columns, int rows) {
    std::vector<Outline> outline;
    addDome(outline, -quarterTurn, quarterTurn, rows, half, 0);
    builder.turned(columns, outline);
}

// Its ends are half balls, pressed to a quarter of a metre.
void addCapsule(PieceBuilder& builder, int columns, int rows) {
    std::vector<Outline> outline;
    addDome(outline, -quarterTurn, 0, rows, half / 2, -half / 2);
    addDome(outline, 0, quarterTurn, rows, half / 2, half / 2);
    builder.turned(columns, outline);
}

void addCylinder(PieceBuilder& builder, int columns) {
    builder.turned(columns,
                   {{.radius = half, .height = -half, .outwards = 1, .up = 0}, {.radius = half, .height = half, .outwards = 1, .up = 0}});
    for (const float side : {-1.0f, 1.0f}) {
        std::vector<Triple> lid;
        for (int corner = 0; corner < columns; corner++) {
            const auto [x, z] = directionAt(side * shareAt(corner, columns));
            lid.push_back({x * half, side * half, z * half});
        }
        builder.flat(lid, {0, side, 0});
    }
}

// A quarter of a flat ring around the middle, from its top to its right.
void addArc(PieceBuilder& builder, int steps) {
    std::vector<std::vector<Corner>> rows;
    for (const float radius : {half - bandWidth, half}) {
        std::vector<Corner>& row = rows.emplace_back();
        for (int step = 0; step <= steps; step++) {
            const float share = shareAt(step, steps);
            const auto [x, y] = directionAt(share / 4);
            row.push_back({.place = {x * radius, y * radius, 0}, .normal = {0, 0, 1}, .share = share});
        }
    }
    builder.rows(rows);
}

// The upper right corner of a square around the middle, from its left to its lower end.
void addCorner(PieceBuilder& builder) {
    std::vector<std::vector<Corner>> rows;
    for (const float reach : {half - bandWidth, half}) {
        rows.push_back({{.place = {0, reach, 0}, .normal = {0, 0, 1}, .share = 0},
                        {.place = {reach, reach, 0}, .normal = {0, 0, 1}, .share = half},
                        {.place = {reach, 0, 0}, .normal = {0, 0, 1}, .share = 1}});
    }
    builder.rows(rows);
}

}

ShapePart pieceMesh(std::size_t kind, MeshDetail detail) {
    PieceBuilder builder;
    switch (kind) {
        case kindNamed("floor"):
            addFloor(builder);
            break;
        case kindNamed("triangle"):
            builder.flat({{-half, -half, 0}, {half, -half, 0}, {0, half, 0}}, {0, 0, 1});
            break;
        case kindNamed("disc"):
            addDisc(builder, counted(detail, 24, 10));
            break;
        case kindNamed("bar"):
        case kindNamed("box"):
            addBox(builder);
            break;
        case kindNamed("sphere"):
            addSphere(builder, counted(detail, 16, 8), counted(detail, 10, 4));
            break;
        case kindNamed("cylinder"):
            addCylinder(builder, counted(detail, 16, 8));
            break;
        case kindNamed("capsule"):
            addCapsule(builder, counted(detail, 12, 6), counted(detail, 4, 2));
            break;
        case kindNamed("arc"):
            addArc(builder, counted(detail, 12, 4));
            break;
        case kindNamed("corner"):
            addCorner(builder);
            break;
        default:
            addPlate(builder);
            break;
    }
    return std::move(builder.part);
}

ShapePart softDot(MeshDetail detail) {
    const int columns = counted(detail, 12, 6);
    std::vector<std::vector<Corner>> rings(3);
    for (int column = 0; column <= columns; column++) {
        const auto [x, y] = directionAt(shareAt(column, columns));
        const auto cornerAt = [&](float radius, float brightness) {
            const Triple place{x * radius, y * radius, 0};
            return Corner{.place = place, .normal = {0, 0, 1}, .share = upwards(place), .brightness = brightness};
        };
        rings[0].push_back(cornerAt(0, 1));
        rings[1].push_back(cornerAt(half * softShare, 1));
        rings[2].push_back(cornerAt(half, 0));
    }
    PieceBuilder builder;
    builder.rows(rings);
    return std::move(builder.part);
}

ShapePart softLine() {
    std::vector<std::vector<Corner>> rows;
    for (const float height : {-half, half}) {
        std::vector<Corner>& row = rows.emplace_back();
        for (const float across : {-1.0f, -softShare, softShare, 1.0f}) {
            const float brightness = static_cast<float>(std::abs(across) < 1);
            row.push_back({.place = {across * half, height, 0}, .normal = {0, 0, 1}, .share = height + half, .brightness = brightness});
        }
    }
    PieceBuilder builder;
    builder.rows(rows);
    return std::move(builder.part);
}

ShapePart twoSided(ShapePart part) {
    const std::size_t cornerCount = part.corners.size();
    const std::size_t indexCount = part.indices.size();
    for (std::size_t index = 0; index < cornerCount; index++) {
        ShapeCorner corner = part.corners[index];
        std::ranges::for_each(corner.normal, [](std::int8_t& number) { number = static_cast<std::int8_t>(-number); });
        part.corners.push_back(corner);
    }
    for (std::size_t index = 0; index < indexCount; index += 3) {
        for (const std::size_t corner : {index, index + 2, index + 1}) {
            part.indices.push_back(static_cast<std::uint16_t>(part.indices[corner] + cornerCount));
        }
    }
    return part;
}

}
