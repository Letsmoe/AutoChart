#include "decoration/element_placement.hpp"

#include <cmath>
#include <numbers>

namespace autochart {
namespace {

float turnOf(const std::vector<float>& degrees, int copy) {
    if (degrees.empty()) {
        return 0;
    }
    return degrees[static_cast<std::size_t>(copy) % degrees.size()];
}

Affine movedAlong(Axis axis, double distance) {
    Affine lift = unmoved;
    lift.at(static_cast<std::size_t>(axis) * 4 + 3) = distance;
    return lift;
}

}

Affine movement(const Motion& motion, double beat, const CopyPlace& copy, const StageTurns& turns) {
    const double run = beat * motion.speed;
    const double share = static_cast<double>(copy.index) / copy.count;
    switch (motion.type) {
        case MotionType::Still:
            return unmoved;
        case MotionType::Spin:
            return turned(motion.axis, (run - std::floor(run)) * 360);
        case MotionType::Sway:
            return turned(motion.axis, motion.amount * std::sin(2 * std::numbers::pi * (run - share)));
        case MotionType::Float:
            return movedAlong(motion.axis, motion.amount * std::sin(2 * std::numbers::pi * (run - share)));
        case MotionType::Rings:
            return turned(motion.axis, turnOf(turns.rings, copy.index));
        case MotionType::LeftLasers:
            return turned(motion.axis, turnOf(turns.leftLasers, copy.index));
        case MotionType::RightLasers:
            return turned(motion.axis, turnOf(turns.rightLasers, copy.index));
    }
    return unmoved;
}

}
