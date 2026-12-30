#pragma once

#include <optional>
#include <span>

namespace autochart {

// Each part from 0 to 1.
struct Color {
    double red = 0;
    double green = 0;
    double blue = 0;

    bool operator==(const Color&) const = default;
};

// Of the notes and sabers; by default those of the mod's own cover.
struct HandColors {
    Color left{1, 0.165, 0.478};
    Color right{0.1, 0.647, 1};

    bool operator==(const HandColors&) const = default;
};

// The two colours of a stage's lights, the two it changes to at the song's peaks, and the notes' colours.
struct StageColors {
    // Of red light events, then of blue ones.
    Color first = HandColors{}.left;
    Color second = HandColors{}.right;
    Color firstAtPeaks = HandColors{}.left;
    Color secondAtPeaks = HandColors{}.right;
    HandColors hands;

    bool operator==(const StageColors&) const = default;
};

// The colours that stand out in a picture, made strong enough for lights. The first light and one hand have the strongest
// of them, and the hands never look alike. Nothing if the picture is all but grey.
std::optional<StageColors> colorsOfPicture(std::span<const Color> pixels);

}
