#include "autochart/stage_colors.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace autochart {
namespace {

constexpr int hueCount = 36;
constexpr double degreesPerHue = 360.0 / hueCount;
// Paler or darker pixels do not show a colour.
constexpr double minChroma = 0.12;
// Of all pixels, counted by how colourful they are. Coloured lettering on black is enough.
constexpr double minColorfulness = 0.003;
// Lights closer than this look alike.
constexpr double minHueDifference = 45;
// Notes closer than this could be taken for the other hand's.
constexpr double minHandHueDifference = 100;
// A colour rarer than this beside the strongest one is chance.
constexpr double minShareOfStrongest = 0.08;
// Turns the hue where the picture has too few colours.
constexpr double substituteTurn = 60;
constexpr double minSaturation = 0.7;
constexpr double maxSaturation = 0.95;

struct HueColor {
    // Degrees from red over green to blue.
    double hue = 0;
    double saturation = 0;
};

struct HueShare {
    double weight = 0;
    double saturationSum = 0;
};

using HueShares = std::array<HueShare, hueCount>;

double largest(const Color& color) {
    return std::max({color.red, color.green, color.blue});
}

double chromaOf(const Color& color) {
    return largest(color) - std::min({color.red, color.green, color.blue});
}

double hueOf(const Color& color) {
    const double chroma = chromaOf(color);
    double sixths = 4 + (color.red - color.green) / chroma;
    if (color.green == largest(color)) {
        sixths = 2 + (color.blue - color.red) / chroma;
    }
    if (color.red == largest(color)) {
        sixths = 6 + (color.green - color.blue) / chroma;
    }
    return std::fmod(sixths * 60, 360);
}

double hueDifference(double first, double second) {
    const double difference = std::abs(first - second);
    return std::min(difference, 360 - difference);
}

Color lightOf(const HueColor& color) {
    const auto part = [&](double offset) {
        const double position = std::fmod(offset + color.hue / 60, 6);
        return 1 - color.saturation * std::clamp(std::min(position, 4 - position), 0.0, 1.0);
    };
    return Color{.red = part(5), .green = part(3), .blue = part(1)};
}

HueShares huesOf(std::span<const Color> pixels) {
    HueShares shares{};
    for (const Color& pixel : pixels) {
        const double chroma = chromaOf(pixel);
        if (chroma < minChroma) {
            continue;
        }
        HueShare& share = shares[static_cast<std::size_t>(hueOf(pixel) / degreesPerHue) % hueCount];
        share.weight += chroma;
        share.saturationSum += chroma * chroma / largest(pixel);
    }
    return shares;
}

// Joins a hue with its neighbours, so that a colour on the border of two counts fully.
HueShare joinedShare(const HueShares& shares, int hue) {
    HueShare joined;
    for (int neighbour : {hue + hueCount - 1, hue, hue + 1}) {
        joined.weight += shares[neighbour % hueCount].weight;
        joined.saturationSum += shares[neighbour % hueCount].saturationSum;
    }
    return joined;
}

bool standsOut(double hue, const std::vector<HueColor>& others) {
    return std::all_of(others.begin(), others.end(),
                       [&](const HueColor& other) { return hueDifference(hue, other.hue) >= minHueDifference; });
}

// The strongest hues that differ from each other, strongest first.
std::vector<HueColor> strongestColors(const HueShares& shares, std::size_t count) {
    std::vector<int> hues(hueCount);
    for (int hue = 0; hue < hueCount; hue++) {
        hues[hue] = hue;
    }
    std::stable_sort(hues.begin(), hues.end(),
                     [&](int first, int second) { return joinedShare(shares, first).weight > joinedShare(shares, second).weight; });
    const double minWeight = minShareOfStrongest * joinedShare(shares, hues.front()).weight;

    std::vector<HueColor> colors;
    for (int hue : hues) {
        const HueShare share = joinedShare(shares, hue);
        const double degrees = (hue + 0.5) * degreesPerHue;
        if (colors.size() == count || share.weight < minWeight || share.weight == 0) {
            break;
        }
        if (standsOut(degrees, colors)) {
            const double saturation = share.saturationSum / share.weight;
            colors.push_back(HueColor{degrees, std::clamp(saturation, minSaturation, maxSaturation)});
        }
    }
    return colors;
}

HueColor turned(const HueColor& color, double degrees) {
    return HueColor{std::fmod(color.hue + degrees + 360, 360), color.saturation};
}

// Fills up with neighbours of the colours that are there.
void complete(std::vector<HueColor>& colors) {
    if (colors.size() == 1) {
        colors.push_back(turned(colors.front(), -substituteTurn));
    }
    if (colors.size() == 2) {
        colors.push_back(turned(colors[0], substituteTurn / 2));
    }
    if (colors.size() == 3) {
        colors.push_back(turned(colors[1], substituteTurn / 2));
    }
}

double saturationOf(const Color& color) {
    return chromaOf(color) / largest(color);
}

bool isWarmer(const HueColor& first, const HueColor& second) {
    return hueDifference(first.hue, 0) < hueDifference(second.hue, 0);
}

}

HandColors handColors(const StageColors& colors) {
    const double left = hueOf(colors.first);
    const double right = hueOf(colors.second);
    if (hueDifference(left, right) >= minHandHueDifference) {
        return HandColors{colors.first, colors.second};
    }
    // Away from the left colour on the side where the right one already is.
    double turn = minHandHueDifference;
    if (std::fmod(right - left + 360, 360) > 180) {
        turn = -minHandHueDifference;
    }
    return HandColors{colors.first, lightOf(turned(HueColor{left, saturationOf(colors.second)}, turn))};
}

std::optional<StageColors> colorsOfPicture(std::span<const Color> pixels) {
    const HueShares shares = huesOf(pixels);
    double colorfulness = 0;
    for (const HueShare& share : shares) {
        colorfulness += share.weight;
    }
    if (pixels.empty() || colorfulness < minColorfulness * pixels.size()) {
        return std::nullopt;
    }

    std::vector<HueColor> colors = strongestColors(shares, 4);
    complete(colors);
    if (isWarmer(colors[1], colors[0])) {
        std::swap(colors[0], colors[1]);
    }
    if (isWarmer(colors[3], colors[2])) {
        std::swap(colors[2], colors[3]);
    }
    return StageColors{
        .first = lightOf(colors[0]), .second = lightOf(colors[1]), .firstAtPeaks = lightOf(colors[2]), .secondAtPeaks = lightOf(colors[3])};
}

}
