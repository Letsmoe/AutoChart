#include "decoration/element_light.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace autochart {
namespace {

// Quicker flashing can cause seizures.
constexpr double mostFlashesPerSecond = 3;
constexpr float fullTurn = 2 * std::numbers::pi_v<float>;
constexpr int eventTypes = 5;
constexpr int leftLaserEvent = 2;
constexpr int rightLaserEvent = 3;
constexpr std::size_t lightWeight = 3 + static_cast<std::size_t>(NamedColor::Light);

// Halved until nothing flashes too quickly.
double safeSpeed(double speed, double beatsPerMinute) {
    while (std::abs(speed) * beatsPerMinute / 60 > mostFlashesPerSecond) {
        speed /= 2;
    }
    return speed;
}

// A stage without the light a channel follows lights it by another one.
Rgb eventLight(int type, const StageLights& lights, int copy) {
    if (const std::optional<Rgb>& light = lights.events.at(static_cast<std::size_t>(type))) {
        return *light;
    }
    if (lights.groups.empty()) {
        return {0, 0, 0};
    }
    const LampGroup& standIn = lights.groups[static_cast<std::size_t>(type) % lights.groups.size()];
    return standIn.lamps[static_cast<std::size_t>(copy) % standIn.lamps.size()];
}

struct FollowedLight {
    const StageLights& lights;
    int copy;

    Rgb operator()(AlwaysLit) const {
        return {1, 1, 1};
    }

    Rgb operator()(LightEventId event) const {
        return eventLight(event.type, lights, copy);
    }

    Rgb operator()(LightGroupId wanted) const {
        const auto group = std::ranges::lower_bound(lights.groups, wanted.id, {}, &LampGroup::id);
        if (group == lights.groups.end() || group->id != wanted.id) {
            return eventLight(wanted.id % eventTypes, lights, copy);
        }
        return group->lamps[static_cast<std::size_t>(copy) % group->lamps.size()];
    }
};

const Rgb& shownColor(NamedColor name, const StageLights& lights) {
    switch (name) {
        case NamedColor::Left:
            return lights.left;
        case NamedColor::Right:
            return lights.right;
        case NamedColor::LeftBoost:
            return lights.leftBoost;
        case NamedColor::RightBoost:
            return lights.rightBoost;
        case NamedColor::Light:
        case NamedColor::White:
            return lights.white;
    }
    return lights.white;
}

NamedColor opposite(NamedColor color) {
    switch (color) {
        case NamedColor::Left:
            return NamedColor::Right;
        case NamedColor::Right:
            return NamedColor::Left;
        case NamedColor::LeftBoost:
            return NamedColor::RightBoost;
        case NamedColor::RightBoost:
            return NamedColor::LeftBoost;
        case NamedColor::Light:
        case NamedColor::White:
            return color;
    }
    return color;
}

// The light on the other side of the lane.
LightDriver opposite(LightDriver light) {
    LightEventId* event = std::get_if<LightEventId>(&light);
    if (event && (event->type == leftLaserEvent || event->type == rightLaserEvent)) {
        event->type = leftLaserEvent + rightLaserEvent - event->type;
    }
    return light;
}

}

double fraction(double value) {
    return value - std::floor(value);
}

DrivenLight drivenLight(const Channel& channel, const StageLights& lights, int copy, bool isSwapped) {
    LightDriver light = channel.light;
    if (isSwapped) {
        light = opposite(light);
    }
    const Rgb rgb = std::visit(FollowedLight{lights, copy}, light);
    return {.rgb = rgb, .strength = channel.rest + (1 - channel.rest) * std::ranges::max(rgb)};
}

Rgb mixedColor(const ColorMix& mix, const DrivenLight& driven, const StageLights& lights, bool isSwapped) {
    Rgb result{mix[0], mix[1], mix[2]};
    for (std::size_t weight = lightWeight + 1; weight < mix.size(); weight++) {
        if (mix[weight] == 0) {
            continue;
        }
        auto name = static_cast<NamedColor>(weight - 3);
        if (isSwapped) {
            name = opposite(name);
        }
        const Rgb& color = shownColor(name, lights);
        std::ranges::transform(result, color, result.begin(), [&](float sum, float part) { return sum + part * mix[weight]; });
    }
    std::ranges::transform(result, driven.rgb, result.begin(),
                           [&](float own, float light) { return std::max(0.0f, own * driven.strength + light * mix[lightWeight]); });
    return result;
}

float runOf(const Channel& channel, const SongMoment& moment) {
    return static_cast<float>(fraction(moment.beat * safeSpeed(channel.speed, moment.beatsPerMinute) + channel.offset));
}

float copyLevel(EffectType effect, float run, const CopyPlace& copy) {
    const float copyShare = static_cast<float>(copy.index) / static_cast<float>(copy.count);
    switch (effect) {
        case EffectType::Pulse:
            return 0.1f + 0.9f * std::exp(-3.5f * run);
        case EffectType::Breathe:
            return 0.12f + 0.88f * (0.5f - 0.5f * std::cos(fullTurn * run));
        case EffectType::Chase:
            return 0.08f + 0.92f * std::exp(-4 * static_cast<float>(fraction(run - copyShare)));
        case EffectType::Steady:
        case EffectType::Sweep:
        case EffectType::Flow:
            return 1;
    }
    return 1;
}

ShapeEffect shapeEffectOf(EffectType effect) {
    if (effect == EffectType::Sweep) {
        return ShapeEffect::Sweep;
    }
    if (effect == EffectType::Flow) {
        return ShapeEffect::Flow;
    }
    return ShapeEffect::None;
}

float shapeLevel(ShapeEffect effect, float run, float phase) {
    switch (effect) {
        case ShapeEffect::Flow:
            return 0.15f + 0.85f * (0.5f + 0.5f * std::cos(fullTurn * (phase - run)));
        case ShapeEffect::Sweep:
            return 0.08f + 0.92f * std::exp(-5 * static_cast<float>(fraction(run - phase)));
        case ShapeEffect::None:
            return 1;
    }
    return 1;
}

}
