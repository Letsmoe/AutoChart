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

// The two colours of a stage's lights, and the two it changes to at the song's peaks.
struct StageColors {
    // Of red light events, then of blue ones; by default the game's own.
    Color first{0.85, 0.085, 0.085};
    Color second{0.188, 0.675, 1};
    Color firstAtPeaks{0.85, 0.085, 0.085};
    Color secondAtPeaks{0.188, 0.675, 1};

    bool operator==(const StageColors&) const = default;
};

// Of the notes and sabers.
struct HandColors {
    Color left;
    Color right;
};

// The lights' two colours, the right one moved away from the left one if hands could mix them up.
HandColors handColors(const StageColors& colors);

// The colours that stand out in a picture, made strong enough for lights. Nothing if the picture is all but grey.
std::optional<StageColors> colorsOfPicture(std::span<const Color> pixels);

}
