#pragma once

#include "decoration/show_drawing.hpp"

namespace autochart {

// Decides how much a show leaves out so that the headset keeps up, from how long its frames really take.
class DetailControl {
public:
    // Both in seconds: the last frame, and what a frame may take.
    const DrawingDetail& update(double frame, double target);

private:
    // Longer than any single hitch, and until more is tried again.
    static constexpr double patience = 0.5;
    static constexpr double shortestTrial = 10;
    static constexpr double longestTrial = 160;

    void showLess();
    void showMore();

    std::size_t step = 0;
    DrawingDetail detail;
    double slowSeconds = 0;
    double goodSeconds = 0;
    // Doubles whenever showing more turned out to be too much.
    double trial = shortestTrial;
    double sinceMore = longestTrial;
};

}
