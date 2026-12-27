#include "decoration/show_drawing.hpp"

#include "drawing_places.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace autochart {
namespace {

constexpr float lightWhiteness = 0.2f;
constexpr float lampWhiteness = 0.3f;
// Copies that move past each other are put in order again after so many frames.
constexpr std::size_t framesPerSorting = 8;
// Metres the player's head may move before a face that is not drawn could be seen.
constexpr double headRoom = 0.6;
constexpr std::size_t materialCount = 2;

double squaredDistance(const Affine& matrix) {
    const Vector away = fromEye(matrix);
    return dot(away, away);
}

float determinant(const Affine& matrix) {
    return static_cast<float>(dot(columnOf(matrix, 0), cross(columnOf(matrix, 1), columnOf(matrix, 2))));
}

// Both the piece and the space around it are mirrored along z, so what turns to the front stays there.
InstanceMatrix forGame(const Affine& matrix) {
    InstanceMatrix result{};
    // The game would draw the back sides of mirrored pieces. All closed ones look the same from both sides of x.
    double across = 1;
    if (determinant(matrix) < 0) {
        across = -1;
    }
    const std::array<double, 4> columnSigns{across, 1, -1, 1};
    const std::array<double, 3> rowSigns{1, 1, -1};
    for (std::size_t column = 0; column < 4; column++) {
        for (std::size_t row = 0; row < 3; row++) {
            const double number = matrix.at(row * 4 + column) * rowSigns.at(row) * columnSigns.at(column);
            result.at(column * 4 + row) = static_cast<float>(number);
        }
    }
    result.back() = 1;
    return result;
}

Rgb dimmed(const Rgb& rgb, float share) {
    return {rgb[0] * share, rgb[1] * share, rgb[2] * share};
}

InstanceColor opaqueColor(const Rgb& rgb) {
    return {std::min(rgb[0], 1.0f), std::min(rgb[1], 1.0f), std::min(rgb[2], 1.0f), 1};
}

// Light is drawn as its pure colour, more or less transparent.
InstanceColor lightColor(const Rgb& rgb, float strength) {
    const float brightest = brightestOf(rgb);
    if (brightest <= 0) {
        return {};
    }
    return {rgb[0] / brightest, rgb[1] / brightest, rgb[2] / brightest, std::min(brightest * strength, 1.0f)};
}

bool hasOneColor(const ShownCopy& copy) {
    return copy.channels[0].effect == ShapeEffect::None && copy.channels[0] == copy.channels[1];
}

bool isBox(std::size_t kind) {
    return kind == kindNamed("box") || kind == kindNamed("bar");
}

bool isFlat(std::size_t kind) {
    return kind == kindNamed("plate") || kind == kindNamed("floor") || kind == kindNamed("triangle") || kind == kindNamed("disc") ||
           kind == kindNamed("arc") || kind == kindNamed("corner");
}

Vector flatNormal(const ShownCopy& copy) {
    if (copy.kind == kindNamed("floor")) {
        return cross(columnOf(copy.matrix, 2), columnOf(copy.matrix, 0));
    }
    return cross(columnOf(copy.matrix, 0), columnOf(copy.matrix, 1));
}

}

ShowDrawing::ShowDrawing(const Options& options) : options(options), paintedCopies(options.mostPaintedCorners) {
    for (std::size_t kind = 0; kind < pieceKindCount; kind++) {
        for (const InstanceMaterial material : {InstanceMaterial::Light, InstanceMaterial::Opaque}) {
            instanceBatches.push_back({.kind = kind, .material = material, .matrices = {}, .colors = {}});
        }
    }
}

void ShowDrawing::draw(const ShowScene& scene, const FlashLimit& limit, const DrawingDetail& detail) {
    const std::span<const ShownCopy> copies = scene.copies();
    const std::vector<float>& shares = limit.copyShares();
    for (InstanceBatch& batch : instanceBatches) {
        batch.matrices.clear();
        batch.colors.clear();
    }
    unsorted.clear();
    omitted = 0;
    const float smallest = smallestKept(copies, detail.keptShare);
    for (std::size_t index = 0; index < copies.size(); index++) {
        const ShownCopy& copy = copies[index];
        if (copy.brightness * shares[index] <= 0 || copy.kind >= builtInKindCount) {
            continue;
        }
        if (sizes[index] < smallest) {
            omitted++;
        } else if (isInstanced(copy)) {
            addInstances(copy, shares[index], detail);
        } else {
            unsorted.push_back(index);
        }
    }
    paintRest(scene, limit, detail);
}

// The colour of glass and of solid round things differs from corner to corner.
bool ShowDrawing::isInstanced(const ShownCopy& copy) const {
    if (!options.hasInstances || !isPiece(copy.kind) || !hasOneColor(copy) || copy.look == Look::Glass) {
        return false;
    }
    return copy.look != Look::Solid || isBox(copy.kind) || isFlat(copy.kind);
}

// How large the smallest copy looks that is still drawn.
float ShowDrawing::smallestKept(std::span<const ShownCopy> copies, float keptShare) {
    sizes.resize(copies.size());
    sortedSizes.clear();
    for (std::size_t index = 0; index < copies.size(); index++) {
        const ShownCopy& copy = copies[index];
        sizes[index] = static_cast<float>(copy.area / (squaredDistance(copy.matrix) + 0.01));
        if (copy.brightness > 0) {
            sortedSizes.push_back(sizes[index]);
        }
    }
    if (keptShare >= 1 || sortedSizes.empty()) {
        return 0;
    }
    const auto left = static_cast<std::ptrdiff_t>(static_cast<float>(sortedSizes.size()) * (1 - keptShare));
    const auto smallest = sortedSizes.begin() + std::min(left, static_cast<std::ptrdiff_t>(sortedSizes.size()) - 1);
    std::ranges::nth_element(sortedSizes, smallest);
    return *smallest;
}

void ShowDrawing::addInstances(const ShownCopy& copy, float share, const DrawingDetail& detail) {
    const Rgb rgb = dimmed(copy.channels.front().rgb, share);
    if (copy.look == Look::Solid) {
        addFaces(copy, rgb);
        return;
    }
    const Affine matrix = turnedToPlayer(copy.kind, copy.matrix);
    if (copy.look == Look::Lamp) {
        addInstance(copy.kind, InstanceMaterial::Opaque, matrix, opaqueColor(whitened(rgb, lampWhiteness)));
    } else {
        addInstance(copy.kind, InstanceMaterial::Light, matrix, lightColor(whitened(rgb, lightWhiteness), 1));
    }
    if (detail.hasHaze && copy.glow > 0) {
        addInstance(copy.kind, InstanceMaterial::Light, widened(matrix), lightColor(rgb, hazeStrength * copy.glow));
    }
}

// Every face of a box has its own shade, so it is a plate of its own. Those the player cannot see are left out.
void ShowDrawing::addFaces(const ShownCopy& copy, const Rgb& rgb) {
    if (isFlat(copy.kind)) {
        const float shade = shadeOf(flatNormal(copy), fromEye(copy.matrix));
        addInstance(copy.kind, InstanceMaterial::Opaque, copy.matrix, opaqueColor(dimmed(rgb, shade)));
        return;
    }
    for (std::size_t axis = 0; axis < 3; axis++) {
        addFace(copy.matrix, axis, 0.5, rgb);
        addFace(copy.matrix, axis, -0.5, rgb);
    }
}

void ShowDrawing::addFace(const Affine& box, std::size_t axis, double side, const Rgb& rgb) {
    const Vector outwards = columnOf(box, axis);
    const Vector right = columnOf(box, (axis + 1) % 3);
    const Vector up = columnOf(box, (axis + 2) % 3);
    const Vector normal = cross(right, up);
    Affine face = box;
    setColumn(face, 0, right);
    setColumn(face, 1, up);
    setColumn(face, 2, normal);
    for (std::size_t row = 0; row < 3; row++) {
        face.at(row * 4 + 3) += outwards.at(row) * side;
    }
    const Vector away = fromEye(face);
    double behind = dot(away, normal);
    if (side * dot(outwards, normal) < 0) {
        behind = -behind;
    }
    const double size = lengthOf(normal);
    if (size > 0 && behind < headRoom * size) {
        addInstance(kindNamed("plate"), InstanceMaterial::Opaque, face, opaqueColor(dimmed(rgb, shadeOf(normal, away))));
    }
}

void ShowDrawing::addInstance(std::size_t kind, InstanceMaterial material, const Affine& matrix, const InstanceColor& color) {
    if (color[3] <= 0) {
        return;
    }
    InstanceBatch& batch = instanceBatches[kind * materialCount + static_cast<std::size_t>(material)];
    batch.matrices.push_back(forGame(matrix));
    batch.colors.push_back(color);
}

// If there is too much to paint, the same is left out as on a headset that cannot keep up.
void ShowDrawing::paintRest(const ShowScene& scene, const FlashLimit& limit, DrawingDetail detail) {
    const std::span<const ShownCopy> copies = scene.copies();
    const auto isTooMuch = [&] {
        std::size_t corners = 0;
        for (const std::size_t index : unsorted) {
            corners += PaintedCopies::cornersOf(copies[index], detail);
        }
        return corners > options.mostPaintedCorners;
    };
    detail.keptShare = 1;
    if (detail.hasHaze && isTooMuch()) {
        detail.hasHaze = false;
    }
    if (detail.mesh == MeshDetail::Fine && isTooMuch()) {
        detail.mesh = MeshDetail::Coarse;
    }
    if (isTooMuch()) {
        keepLargest(copies, detail);
    }
    sortPainted(copies);
    paintedCopies.paint(copies, paintedOrder, limit.copyShares(), detail);
}

void ShowDrawing::keepLargest(std::span<const ShownCopy> copies, const DrawingDetail& detail) {
    std::ranges::stable_sort(unsorted, std::greater{}, [&](std::size_t index) { return sizes[index]; });
    std::size_t corners = 0;
    std::size_t kept = 0;
    while (kept < unsorted.size()) {
        corners += PaintedCopies::cornersOf(copies[unsorted[kept]], detail);
        if (corners > options.mostPaintedCorners) {
            break;
        }
        kept++;
    }
    omitted += unsorted.size() - kept;
    unsorted.resize(kept);
    std::ranges::sort(unsorted);
}

void ShowDrawing::sortPainted(std::span<const ShownCopy> copies) {
    framesSinceSorting++;
    if (unsorted == lastUnsorted && framesSinceSorting < framesPerSorting) {
        return;
    }
    framesSinceSorting = 0;
    lastUnsorted = unsorted;
    distances.resize(copies.size());
    for (const std::size_t index : unsorted) {
        distances[index] = static_cast<float>(squaredDistance(copies[index].matrix));
    }
    paintedOrder = unsorted;
    std::ranges::stable_sort(paintedOrder, std::greater{}, [&](std::size_t index) { return distances[index]; });
}

}
