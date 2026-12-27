#include "decoration/flash_guard.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace autochart {
namespace {

constexpr double eyeHeight = 1.7;
constexpr std::size_t fieldsAlongEdge = 8;
// How many full fields make the whole picture full.
constexpr double fieldsInPicture = 16;

// The part of a sphere's surface, at a distance of one metre, that a field covers, and the most one thing can.
constexpr double fieldSize = 0.03;
constexpr double mostSize = 0.5;
// Square metres that keep what is at the eye from being endlessly large.
constexpr double nearest = 0.01;

// A change by this share of the brighter side, and by at least this much, is one the eye takes for a flash.
constexpr double leastShare = 0.1;
constexpr double leastChange = 0.02;
constexpr double tolerance = 1e-9;

// What a part of the stage counts for in the whole.
constexpr double stagePartSize = 0.1;

std::size_t fieldOnEdge(double place, double largest) {
    const double share = (place / largest + 1) / 2;
    return std::min(fieldsAlongEdge - 1, static_cast<std::size_t>(share * fieldsAlongEdge));
}

std::size_t fieldOn(std::size_t side, double across, double up, double largest) {
    const std::size_t row = side * fieldsAlongEdge + fieldOnEdge(up, largest);
    return row * fieldsAlongEdge + fieldOnEdge(across, largest);
}

// The brightest a field may become without that being a flash.
double mostWithoutFlash(double low) {
    return std::max(low + leastChange, low / (1 - leastShare));
}

double luminance(const Rgb& rgb) {
    return 0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2];
}

double redness(const Rgb& rgb) {
    return std::max(0.0, double{rgb[0]} - rgb[1] - rgb[2]);
}

}

std::size_t viewFieldAt(double x, double y, double z) {
    const double largest = std::max({std::abs(x), std::abs(y), std::abs(z), tolerance});
    if (largest == std::abs(x)) {
        return fieldOn(2 + static_cast<std::size_t>(x >= 0), z, y, largest);
    }
    if (largest == std::abs(y)) {
        return fieldOn(4 + static_cast<std::size_t>(y >= 0), x, z, largest);
    }
    return fieldOn(static_cast<std::size_t>(z >= 0), x, y, largest);
}

ViewFlashes::ViewFlashes() {
    reset();
}

void ViewFlashes::reset() {
    for (Field& field : fields) {
        field.high = 0;
        field.isRising = true;
        field.flashes.fill(-std::numeric_limits<double>::infinity());
        field.gain = 1;
    }
}

void ViewFlashes::startMoment() {
    for (Field& field : fields) {
        field.base = 0;
        field.rise = 0;
        field.shown = 0;
    }
}

void ViewFlashes::want(std::size_t field, double before, double wanted, double share) {
    const double base = std::min(wanted, before);
    const double rise = std::max(0.0, wanted - before);
    if (field != viewFieldCount) {
        fields[field].base += base;
        fields[field].rise += rise;
    }
    fields.back().base += base * share;
    fields.back().rise += rise * share;
}

void ViewFlashes::allow(double seconds) {
    for (Field& field : fields) {
        field.gain = gainOf(field, seconds);
    }
}

double ViewFlashes::gain(std::size_t field) const {
    return std::min(fields[field].gain, fields.back().gain);
}

void ViewFlashes::show(std::size_t field, double light, double share) {
    if (field != viewFieldCount) {
        fields[field].shown += light;
    }
    fields.back().shown += light * share;
}

void ViewFlashes::follow(double seconds) {
    for (Field& field : fields) {
        followField(field, seconds);
    }
}

double ViewFlashes::gainOf(const Field& field, double seconds) {
    if (field.isRising || seconds - field.flashes.front() >= 1 - tolerance) {
        return 1;
    }
    const double room = mostWithoutFlash(field.low) - field.base;
    if (field.rise <= room) {
        return 1;
    }
    return std::max(0.0, room / field.rise);
}

void ViewFlashes::followField(Field& field, double seconds) {
    const double light = field.shown;
    if (field.isRising) {
        field.high = std::max(field.high, light);
        if (light < field.high - std::max(leastChange, leastShare * field.high)) {
            field.isRising = false;
            field.low = light;
        }
        return;
    }
    field.low = std::min(field.low, light);
    if (light <= mostWithoutFlash(field.low) * (1 + tolerance)) {
        return;
    }
    field.isRising = true;
    field.high = light;
    std::ranges::rotate(field.flashes, field.flashes.begin() + 1);
    field.flashes.back() = seconds;
}

FlashLimit::FlashLimit(std::vector<float> lightSizes, std::size_t stagePartCount)
    : sizes(std::move(lightSizes)), copies(sizes.size(), 1), parts(stagePartCount, 1), lights(sizes.size() + stagePartCount + 1) {
    for (std::size_t index = 0; index < sizes.size(); index++) {
        lights[index].share = 1 / fieldsInPicture;
    }
}

void FlashLimit::apply(const ShowScene& scene, double seconds) {
    look(scene);
    if (isFresh) {
        startOver();
    }
    std::ranges::for_each(kinds, &ViewFlashes::startMoment);
    for (const Light& light : lights) {
        for (std::size_t kind = 0; kind < kinds.size(); kind++) {
            kinds[kind].want(light.field, light.shown[kind], light.wanted[kind], light.share);
        }
    }
    std::ranges::for_each(kinds, [&](ViewFlashes& kind) { kind.allow(seconds); });
    for (std::size_t index = 0; index < copies.size(); index++) {
        copies[index] = show(lights[index]);
    }
    for (std::size_t index = 0; index < parts.size(); index++) {
        parts[index] = show(lights[copies.size() + index]);
    }
    stage = show(lights.back());
    std::ranges::for_each(kinds, [&](ViewFlashes& kind) { kind.follow(seconds); });
}

void FlashLimit::startOver() {
    isFresh = false;
    std::ranges::for_each(kinds, &ViewFlashes::reset);
    std::ranges::for_each(lights, [](Light& light) { light.shown = light.wanted; });
}

void FlashLimit::look(const ShowScene& scene) {
    const std::span<const ShownCopy> shownCopies = scene.copies();
    for (std::size_t index = 0; index < shownCopies.size(); index++) {
        lookAt(shownCopies[index], sizes[index], lights[index]);
    }
    const std::span<const StagePart> stageParts = scene.stageParts();
    for (std::size_t index = 0; index < stageParts.size(); index++) {
        const StagePart& part = stageParts[index];
        if (part.brightness || part.color) {
            want(lights[shownCopies.size() + index], part.color.value_or(Rgb{1, 1, 1}), stagePartSize * part.brightness.value_or(1));
        }
    }
    lights.back().wanted = {scene.stageMood().brightness, 0};
}

void FlashLimit::lookAt(const ShownCopy& copy, float shapeSize, Light& light) const {
    if (copy.brightness == 0) {
        light.wanted = {};
        return;
    }
    const double x = copy.matrix[3];
    const double y = copy.matrix[7] - eyeHeight;
    const double z = copy.matrix[11];
    const double seen = double{copy.area} * shapeSize / (x * x + y * y + z * z + nearest);
    Rgb mean{};
    for (std::size_t channel = 0; channel < copy.channelCount; channel++) {
        const Rgb& rgb = copy.channels.at(channel).rgb;
        std::ranges::transform(mean, rgb, mean.begin(),
                               [&](float sum, float part) { return sum + part / static_cast<float>(copy.channelCount); });
    }
    light.field = viewFieldAt(x, y, z);
    want(light, mean, std::min(seen, mostSize) / fieldSize);
}

void FlashLimit::want(Light& light, const Rgb& rgb, double size) {
    light.wanted = {luminance(rgb) * size, redness(rgb) * size};
}

// Returns the share of its brightness.
float FlashLimit::show(Light& light) {
    double share = 1;
    for (std::size_t kind = 0; kind < kinds.size(); kind++) {
        const double before = light.shown[kind];
        const double wanted = light.wanted[kind];
        if (wanted > before) {
            share = std::min(share, (before + (wanted - before) * kinds[kind].gain(light.field)) / wanted);
        }
    }
    for (std::size_t kind = 0; kind < kinds.size(); kind++) {
        light.shown[kind] = light.wanted[kind] * share;
        kinds[kind].show(light.field, light.shown[kind], light.share);
    }
    return static_cast<float>(share);
}

}
