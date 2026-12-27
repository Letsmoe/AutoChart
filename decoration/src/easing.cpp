#include "decoration/easing.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace autochart {
namespace {

constexpr double pi = std::numbers::pi;

// The first two have no ends.
constexpr std::array<std::string_view, 12> curveNames{"linear", "step", "Sine", "Quad", "Cubic",   "Quart",
                                                      "Quint",  "Expo", "Circ", "Back", "Elastic", "Bounce"};

double square(double value) {
    return value * value;
}

// The lowest of four parabolas, one for each bounce.
double bouncedOut(double share) {
    return std::min({
        121.0 / 16 * square(share),
        363.0 / 40 * square(share - 6.0 / 11) + 7.0 / 10,
        4356.0 / 361 * square(share - 179.0 / 220) + 91.0 / 100,
        54.0 / 5 * square(share - 19.0 / 20) + 973.0 / 1000,
    });
}

double inward(Curve curve, double share) {
    switch (curve) {
        case Curve::Linear:
        case Curve::Step:
            return share;
        case Curve::Sine:
            return 1 - std::cos(pi / 2 * share);
        case Curve::Quad:
            return square(share);
        case Curve::Cubic:
            return square(share) * share;
        case Curve::Quart:
            return square(square(share));
        case Curve::Quint:
            return square(square(share)) * share;
        case Curve::Expo:
            return (std::exp2(10 * share) - 1) / 1023;
        case Curve::Circ:
            return 1 - std::sqrt(std::max(0.0, 1 - square(share)));
        case Curve::Back:
            return square(share) * share - share * std::sin(share * pi);
        case Curve::Elastic:
            return std::sin(13 * pi / 2 * share) * std::exp2(10 * (share - 1));
        case Curve::Bounce:
            return 1 - bouncedOut(1 - share);
    }
    return share;
}

double atBothEnds(Curve curve, double share) {
    if (share < 0.5) {
        return inward(curve, 2 * share) / 2;
    }
    return 1 - inward(curve, 2 - 2 * share) / 2;
}

std::optional<CurveEnd> takeEnd(std::string_view& name) {
    constexpr std::array<std::pair<std::string_view, CurveEnd>, 3> ends{
        {{"inOut", CurveEnd::InOut}, {"in", CurveEnd::In}, {"out", CurveEnd::Out}}};
    for (const auto& [word, end] : ends) {
        if (name.starts_with(word)) {
            name.remove_prefix(word.size());
            return end;
        }
    }
    return std::nullopt;
}

}

std::optional<Easing> easingNamed(std::string_view name) {
    if (name == "linear") {
        return Easing{Curve::Linear};
    }
    if (name == "step") {
        return Easing{Curve::Step};
    }
    const std::optional<CurveEnd> end = takeEnd(name);
    const auto curve = std::ranges::find(curveNames.begin() + 2, curveNames.end(), name);
    if (!end || curve == curveNames.end()) {
        return std::nullopt;
    }
    return Easing{static_cast<Curve>(curve - curveNames.begin()), *end};
}

double eased(Easing easing, double share) {
    if (easing.curve == Curve::Linear) {
        return share;
    }
    if (easing.curve == Curve::Step) {
        return std::floor(share);
    }
    switch (easing.end) {
        case CurveEnd::In:
            return inward(easing.curve, share);
        case CurveEnd::Out:
            return 1 - inward(easing.curve, 1 - share);
        case CurveEnd::InOut:
            return atBothEnds(easing.curve, share);
    }
    return share;
}

}
