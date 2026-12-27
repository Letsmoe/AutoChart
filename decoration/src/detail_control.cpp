#include "decoration/detail_control.hpp"

#include <algorithm>
#include <array>

namespace autochart {
namespace {

// A frame that takes this much longer than it may was not ready in time.
constexpr double lateShare = 1.2;
// Frames this long are breaks of the game, such as while a level loads.
constexpr double longestFrame = 0.25;

constexpr std::array<DrawingDetail, 9> steps{{
    {},
    {.hasHaze = false},
    {.hasHaze = false, .mesh = MeshDetail::Coarse},
    {.hasHaze = false, .mesh = MeshDetail::Coarse, .keptShare = 0.8f},
    {.hasHaze = false, .mesh = MeshDetail::Coarse, .keptShare = 0.6f},
    {.hasHaze = false, .mesh = MeshDetail::Coarse, .keptShare = 0.45f},
    {.hasHaze = false, .mesh = MeshDetail::Coarse, .keptShare = 0.3f},
    {.hasHaze = false, .mesh = MeshDetail::Coarse, .keptShare = 0.2f},
    {.hasHaze = false, .mesh = MeshDetail::Coarse, .keptShare = 0.1f},
}};

}

const DrawingDetail& DetailControl::update(double frame, double target) {
    if (frame > longestFrame || target <= 0) {
        return detail;
    }
    sinceMore += frame;
    // Single late frames are forgiven, but they count until as many good ones have come.
    if (frame > target * lateShare) {
        slowSeconds += frame;
        goodSeconds = 0;
    } else {
        slowSeconds = std::max(0.0, slowSeconds - frame);
        goodSeconds += frame;
    }
    if (slowSeconds > patience) {
        showLess();
    }
    if (goodSeconds > trial) {
        showMore();
    }
    return detail;
}

void DetailControl::showLess() {
    if (sinceMore < shortestTrial) {
        trial = std::min(longestTrial, trial * 2);
    }
    slowSeconds = 0;
    step = std::min(step + 1, steps.size() - 1);
    detail = steps.at(step);
}

void DetailControl::showMore() {
    goodSeconds = 0;
    if (step == 0) {
        return;
    }
    sinceMore = 0;
    step--;
    detail = steps.at(step);
}

}
