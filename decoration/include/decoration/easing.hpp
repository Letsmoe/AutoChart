#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace autochart {

// How a value goes from one point to the next, by the curves of Noodle Extensions and Chroma.
enum class Curve : std::uint8_t { Linear, Step, Sine, Quad, Cubic, Quart, Quint, Expo, Circ, Back, Elastic, Bounce };
enum class CurveEnd : std::uint8_t { In, Out, InOut };

struct Easing {
    Curve curve = Curve::Linear;
    // Where it is slow. Has no meaning for Linear and Step.
    CurveEnd end = CurveEnd::In;

    bool operator==(const Easing&) const = default;
};

// Such as "linear" or "inOutSine".
std::optional<Easing> easingNamed(std::string_view name);

// share goes from 0 to 1; the result may go beyond.
double eased(Easing easing, double share);

}
