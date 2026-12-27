#pragma once

#include "decoration/show_scene.hpp"

#include <vector>

// Keeps every place in the picture, and the picture as a whole, from flashing more than three times in a second,
// because that can cause seizures. The site computes the same; its docs/elements.md describes the rule.
namespace autochart {

// The view is a cube around the eye with 8 times 8 fields on each side.
inline constexpr std::size_t viewFieldCount = 6 * 8 * 8;

// The field in which the eye sees a place, given from the eye in the site's coordinates.
std::size_t viewFieldAt(double x, double y, double z);

// One kind of light, in every field and in the whole, which comes after the fields.
class ViewFlashes {
public:
    ViewFlashes();

    // What was shown before does not count any more.
    void reset();
    void startMoment();
    // A light that shows before and wants to show wanted. share is how much of it counts in the whole.
    void want(std::size_t field, double before, double wanted, double share);
    void allow(double seconds);
    // How much of what is added may be shown in a field, by itself and by the whole.
    double gain(std::size_t field) const;
    void show(std::size_t field, double light, double share);
    void follow(double seconds);

private:
    static constexpr std::size_t mostFlashesPerSecond = 3;

    struct Field {
        // What stays or goes on, and what is added to it if nothing is held back.
        double base = 0;
        double rise = 0;
        double gain = 1;
        double shown = 0;
        double low = 0;
        double high = 0;
        bool isRising = true;
        // Of the last flashes, the oldest one first.
        std::array<double, mostFlashesPerSecond> flashes{};
    };

    static double gainOf(const Field& field, double seconds);
    static void followField(Field& field, double seconds);

    std::array<Field, viewFieldCount + 1> fields;
};

class FlashLimit {
public:
    // sizes say for each copy how much light its shape gives, compared to a piece as large as the shape's scale.
    FlashLimit(std::vector<float> sizes, std::size_t stagePartCount);

    // What comes next has nothing to do with what was shown.
    void reset() {
        isFresh = true;
    }

    // seconds are those the player lives through, however fast the song is played.
    void apply(const ShowScene& scene, double seconds);

    // How much of the brightness of each copy, stage part and the stage itself may be shown.
    const std::vector<float>& copyShares() const {
        return copies;
    }
    const std::vector<float>& partShares() const {
        return parts;
    }
    float stageShare() const {
        return stage;
    }

private:
    struct Light {
        std::size_t field = viewFieldCount;
        // How much of it counts in the whole.
        double share = 1;
        // By kind: its brightness, and how red it is, which is more dangerous than other colours.
        std::array<double, 2> wanted{};
        std::array<double, 2> shown{};
    };

    void look(const ShowScene& scene);
    void lookAt(const ShownCopy& copy, float size, Light& light) const;
    static void want(Light& light, const Rgb& rgb, double size);
    void startOver();
    float show(Light& light);

    std::vector<float> sizes;
    std::vector<float> copies;
    std::vector<float> parts;
    float stage = 1;
    // Of the copies, the parts of the stage, and the stage itself.
    std::vector<Light> lights;
    std::array<ViewFlashes, 2> kinds;
    bool isFresh = true;
};

}
