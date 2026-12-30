#include "show_player.hpp"

#include "autochart/errors.hpp"
#include "decoration/element_shapes.hpp"

#include <algorithm>
#include <array>
#include <mutex>
#include <optional>

namespace autochart::pc {
namespace {

// A stage has a few hundred lamps.
constexpr std::size_t mostLamps = 100'000;

Rgb rgbOf(const float (&color)[3]) {
    return {color[0], color[1], color[2]};
}

void copyTurns(std::vector<float>& turns, const float* source, std::int32_t count) {
    turns.assign(source, source + std::max(count, 0));
}

StagePose poseOf(const AutoChartPose& pose) {
    StagePose copy;
    std::ranges::copy(pose.position, copy.position.begin());
    std::ranges::copy(pose.rotation, copy.rotation.begin());
    std::ranges::copy(pose.scale, copy.scale.begin());
    return copy;
}

AutoChartPose poseOf(const StagePose& pose) {
    AutoChartPose copy{};
    std::ranges::copy(pose.position, copy.position);
    std::ranges::copy(pose.rotation, copy.rotation);
    std::ranges::copy(pose.scale, copy.scale);
    return copy;
}

bool isInSamePlace(const StagePart& first, const StagePart& second) {
    return first.position == second.position && first.rotation == second.rotation && first.scale == second.scale &&
           first.around == second.around;
}

std::int32_t flagIf(bool condition, AutoChartTargetFlag flag) {
    return static_cast<std::int32_t>(condition) * flag;
}

std::int32_t visibilityOf(const StagePart& part) {
    if (!part.brightness) {
        return 0;
    }
    return flagIf(*part.brightness > 0, AUTOCHART_TARGET_SHOWN) | flagIf(*part.brightness <= 0, AUTOCHART_TARGET_HIDDEN);
}

std::int32_t placeFlags(const StagePart& part, const StagePart& before) {
    std::int32_t flags = flagIf(isMoved(part), AUTOCHART_TARGET_IS_MOVED) | flagIf(isResized(part), AUTOCHART_TARGET_IS_RESIZED) |
                         flagIf(!isInSamePlace(part, {}), AUTOCHART_TARGET_IS_ELSEWHERE);
    if (!isInSamePlace(part, before)) {
        flags |= flagIf(isMoved(part) || isMoved(before), AUTOCHART_TARGET_MOVES) |
                 flagIf(isTurned(part) || isTurned(before), AUTOCHART_TARGET_TURNS) |
                 flagIf(isResized(part) || isResized(before), AUTOCHART_TARGET_RESIZES);
    }
    return flags;
}

AutoChartOptional optionalOf(const std::optional<float>& value) {
    return {.isSet = static_cast<std::int32_t>(value.has_value()), .value = value.value_or(0)};
}

struct PieceMesh {
    std::vector<Triple> corners;
    std::vector<Triple> normals;
    std::vector<std::int32_t> indices;
    AutoChartMesh view{};
};

PieceMesh mirrored(const ShapePart& part) {
    PieceMesh mesh;
    for (const ShapeCorner& corner : part.corners) {
        const auto& [x, y, z] = corner.position;
        mesh.corners.push_back({x, y, -z});
        const auto& [acrossByte, upByte, alongByte] = corner.normal;
        mesh.normals.push_back(
            {static_cast<float>(acrossByte) / 127, static_cast<float>(upByte) / 127, -static_cast<float>(alongByte) / 127});
    }
    mesh.indices.assign(part.indices.begin(), part.indices.end());
    mesh.view = {.corners = mesh.corners.data()->data(),
                 .normals = mesh.normals.data()->data(),
                 .indices = mesh.indices.data(),
                 .cornerCount = static_cast<std::int32_t>(mesh.corners.size()),
                 .indexCount = static_cast<std::int32_t>(mesh.indices.size())};
    return mesh;
}

std::vector<PieceMesh> allPieces(MeshDetail detail) {
    std::vector<PieceMesh> pieces;
    for (std::size_t kind = 0; kind < pieceKindCount; kind++) {
        pieces.push_back(mirrored(plainPiece(kind, detail)));
    }
    return pieces;
}

}

ShowPlayer::ShowPlayer(std::unique_ptr<PreparedShow> prepared) : show(std::move(prepared)), drawing({.hasInstances = false}) {}

Json ShowPlayer::description() const {
    Json parts = Json::array();
    for (const StagePart& part : show->scene.stageParts()) {
        const StageSearch& search = show->scene.show().elements[part.element].stage;
        parts.push_back(Json{
            {"element", part.element}, {"copy", part.copy}, {"duplicates", search.duplicates.has_value()}, {"isRelit", search.isRelit}});
    }
    return Json{{"elements", show->scene.show().elements.size()},
                {"copies", show->scene.copies().size()},
                {"changesBrightness", show->changesBrightness()},
                {"changesFog", show->changesFog()},
                {"stageParts", parts}};
}

void ShowPlayer::addPaths(const Json& added) {
    for (const Json& path : added) {
        paths.add(path.get<std::string>());
    }
}

Json ShowPlayer::find(std::size_t element) const {
    return paths.find(show->scene.show().elements.at(element).stage);
}

std::size_t ShowPlayer::addTarget(std::span<const std::int32_t> stageParts, bool isRelit, const AutoChartPose& rest) {
    Target target{.parts = {}, .isRelit = isRelit, .rest = poseOf(rest), .shown = {}};
    for (const std::int32_t part : stageParts) {
        if (part < 0 || static_cast<std::size_t>(part) >= show->scene.stageParts().size()) {
            throw UserError("The show has no such part.");
        }
        target.parts.push_back(static_cast<std::size_t>(part));
    }
    if (target.parts.empty()) {
        throw UserError("A target needs a part of the show.");
    }
    targets.push_back(std::move(target));
    return targets.size() - 1;
}

void ShowPlayer::setStage(const Json& stage) {
    drawing = ShowDrawing({.hasInstances = stage.at("hasInstances").get<bool>()});
    lights.groups.clear();
    std::size_t lampCount = 0;
    for (const Json& group : stage.at("groups")) {
        const auto lamps = group.at("lamps").get<std::size_t>();
        lampCount += lamps;
        if (lamps > mostLamps || lampCount > mostLamps) {
            throw UserError("This stage has too many lamps.");
        }
        lights.groups.push_back({.id = group.at("id").get<int>(), .lamps = std::vector<Rgb>(lamps)});
    }
}

AutoChartFrame ShowPlayer::update(const AutoChartMoment& moment) {
    look(moment);
    const double beat = show->tempo.beat(moment.songSeconds);
    show->scene.update({.beat = beat, .beatsPerMinute = show->tempo.beatsPerMinuteAt(beat)}, lights, turns);
    show->limit.apply(show->scene, moment.clockSeconds);
    updateTargets();
    const DrawingDetail& detail = control.update(moment.lastFrameSeconds, moment.frameSeconds);
    drawing.draw(show->scene, show->limit, detail);
    listBatches();
    return frame(detail);
}

void ShowPlayer::look(const AutoChartMoment& moment) {
    lights.left = rgbOf(moment.left);
    lights.right = rgbOf(moment.right);
    lights.white = rgbOf(moment.white);
    lights.leftBoost = rgbOf(moment.leftBoost);
    lights.rightBoost = rgbOf(moment.rightBoost);
    for (std::size_t type = 0; type < lights.events.size(); type++) {
        lights.events.at(type).reset();
        if (moment.hasEventLight[type] != 0) {
            lights.events.at(type) = rgbOf(moment.eventLights[type]);
        }
    }
    const float* lamp = moment.lamps;
    for (LampGroup& group : lights.groups) {
        for (Rgb& color : group.lamps) {
            color = {lamp[0], lamp[1], lamp[2]};
            lamp += color.size();
        }
    }
    copyTurns(turns.rings, moment.ringTurns, moment.ringCount);
    copyTurns(turns.leftLasers, moment.leftLaserTurns, moment.laserCount);
    copyTurns(turns.rightLasers, moment.rightLaserTurns, moment.laserCount);
}

void ShowPlayer::updateTargets() {
    states.clear();
    for (Target& target : targets) {
        StagePart part = mergedPart(show->scene.stageParts(), target.parts);
        states.push_back(stateOf(target, part));
        target.shown = std::move(part);
    }
}

AutoChartTarget ShowPlayer::stateOf(const Target& target, const StagePart& part) const {
    AutoChartTarget state{.pose = poseOf(movedPose(part, target.rest)),
                          .flags = visibilityOf(part) | placeFlags(part, target.shown),
                          .brightness = 1,
                          .color = {1, 1, 1},
                          .glow = part.glow.value_or(1)};
    if (target.isRelit) {
        light(target, part, state);
    }
    return state;
}

// The flash limit counts every part by itself, so the one that is held back most decides.
void ShowPlayer::light(const Target& target, const StagePart& part, AutoChartTarget& state) const {
    if (!part.brightness && !part.color) {
        return;
    }
    float share = 1;
    for (const std::size_t index : target.parts) {
        share = std::min(share, show->limit.partShares()[index]);
    }
    state.flags |= AUTOCHART_TARGET_HAS_BRIGHTNESS;
    state.brightness = part.brightness.value_or(1) * share;
    if (part.color) {
        state.flags |= AUTOCHART_TARGET_HAS_COLOR;
        std::ranges::copy(*part.color, state.color);
    }
}

void ShowPlayer::listBatches() {
    batches.clear();
    for (const InstanceBatch& batch : drawing.batches()) {
        if (batch.matrices.empty()) {
            continue;
        }
        batches.push_back({.kind = static_cast<std::int32_t>(batch.kind),
                           .material = static_cast<std::int32_t>(batch.material),
                           .count = static_cast<std::int32_t>(batch.matrices.size()),
                           .unused = 0,
                           .matrices = batch.matrices.data()->data(),
                           .colors = batch.colors.data()->data()});
    }
}

AutoChartFrame ShowPlayer::frame(const DrawingDetail& detail) const {
    static_assert(sizeof(Color8) == 4 && sizeof(Triple) == 3 * sizeof(float));
    const PaintedCopies& painted = drawing.painted();
    const StageMood& mood = show->scene.stageMood();
    return {.targets = states.data(),
            .batches = batches.data(),
            .corners = reinterpret_cast<const float*>(painted.positions().data()),
            .cornerColors = reinterpret_cast<const std::uint8_t*>(painted.colors().data()),
            .indices = reinterpret_cast<const std::int32_t*>(painted.triangles().data()),
            .targetCount = static_cast<std::int32_t>(states.size()),
            .batchCount = static_cast<std::int32_t>(batches.size()),
            .cornerCount = static_cast<std::int32_t>(painted.positions().size()),
            .indexCount = static_cast<std::int32_t>(painted.triangles().size()),
            .hasNewCorners = static_cast<std::int32_t>(painted.hasNewPositions()),
            .hasNewColors = static_cast<std::int32_t>(painted.hasNewColors()),
            .hasNewIndices = static_cast<std::int32_t>(painted.hasNewTriangles()),
            .detail = static_cast<std::int32_t>(detail.mesh),
            .stageBrightness = mood.brightness * show->limit.stageShare(),
            .fogDensity = optionalOf(mood.fogDensity),
            .fogOffset = optionalOf(mood.fogOffset),
            .fogFloor = optionalOf(mood.fogFloor),
            .fogHeight = optionalOf(mood.fogHeight),
            .unused = 0};
}

const AutoChartMesh* pieceMesh(std::size_t kind, MeshDetail detail) {
    static const std::array<std::vector<PieceMesh>, 2> pieces{allPieces(MeshDetail::Fine), allPieces(MeshDetail::Coarse)};
    if (kind >= pieceKindCount) {
        return nullptr;
    }
    return &pieces.at(static_cast<std::size_t>(detail))[kind].view;
}

}
