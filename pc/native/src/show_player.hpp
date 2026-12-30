#pragma once

#include "autochart_show.h"
#include "decoration/detail_control.hpp"
#include "decoration/prepared_show.hpp"
#include "decoration/show_drawing.hpp"
#include "decoration/stage_pose.hpp"
#include "decoration/stage_search.hpp"

#include <nlohmann/json.hpp>

#include <memory>
#include <span>
#include <vector>

namespace autochart::pc {

using Json = nlohmann::json;

// A level's light show on a stage that somebody else looks after.
class ShowPlayer {
public:
    explicit ShowPlayer(std::unique_ptr<PreparedShow> prepared);

    Json description() const;
    void addPaths(const Json& added);
    Json find(std::size_t element) const;
    std::size_t addTarget(std::span<const std::int32_t> stageParts, bool isRelit, const AutoChartPose& rest);
    void setStage(const Json& stage);
    AutoChartFrame update(const AutoChartMoment& moment);

private:
    struct Target {
        std::vector<std::size_t> parts;
        bool isRelit = false;
        StagePose rest;
        // What the show said last.
        StagePart shown;
    };

    void look(const AutoChartMoment& moment);
    void updateTargets();
    AutoChartTarget stateOf(const Target& target, const StagePart& part) const;
    void light(const Target& target, const StagePart& part, AutoChartTarget& state) const;
    void listBatches();
    AutoChartFrame frame(const DrawingDetail& detail) const;

    std::unique_ptr<PreparedShow> show;
    StagePaths paths;
    StageLights lights;
    StageTurns turns;
    std::vector<Target> targets;
    ShowDrawing drawing;
    DetailControl control;
    // What the last frame points to.
    std::vector<AutoChartTarget> states;
    std::vector<AutoChartBatch> batches;
};

// Null if there is no such piece.
const AutoChartMesh* pieceMesh(std::size_t kind, MeshDetail detail);

}
