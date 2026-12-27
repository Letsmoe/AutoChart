#include "cue_reader.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>

namespace autochart {
namespace {

// Those of a channel, in the order of NamedColor.
constexpr std::array<std::string_view, namedColorCount> colorNames{"light", "left", "right", "white", "leftBoost", "rightBoost"};

// The largest whole number up to which a double knows every other one.
constexpr double mostRepeats = 9'007'199'254'740'991;

// Like #ff2d8e.
ColorMix ownColor(const std::string& text) {
    unsigned value = 0;
    const char* end = text.data() + text.size();
    const auto [read, failure] = std::from_chars(text.data() + 1, end, value, 16);
    assertThat(text.size() == 7 && failure == std::errc{} && read == end);
    ColorMix mix{};
    mix[0] = static_cast<float>(value >> 16) / 255;
    mix[1] = static_cast<float>(value >> 8 & 255) / 255;
    mix[2] = static_cast<float>(value & 255) / 255;
    return mix;
}

ColorMix readColor(const Json& value) {
    const std::string& text = value.get_ref<const std::string&>();
    assertThat(text != colorNames.front());
    return readChannelColor(value);
}

std::size_t widthOf(bool isTriple) {
    if (isTriple) {
        return 3;
    }
    return 1;
}

}

const Json* fieldOf(const Json& object, const char* name) {
    const auto found = object.find(name);
    if (found == object.end()) {
        return nullptr;
    }
    return &*found;
}

double finiteNumber(const Json& value) {
    assertThat(value.is_number());
    const auto number = value.get<double>();
    assertThat(std::isfinite(number));
    return number;
}

double numberFromZero(const Json& value) {
    const double number = finiteNumber(value);
    assertThat(number >= 0);
    return number;
}

double wholeNumber(const Json& value, double minimum, double maximum) {
    const double number = finiteNumber(value);
    assertThat(number >= minimum && number <= maximum && number == std::floor(number));
    return number;
}

float toFloat(double number) {
    constexpr double largest = std::numeric_limits<float>::max();
    return static_cast<float>(std::clamp(number, -largest, largest));
}

Triple tripleOf(const Json& value) {
    assertThat(value.is_array() && value.size() == 3);
    return {toFloat(finiteNumber(value[0])), toFloat(finiteNumber(value[1])), toFloat(finiteNumber(value[2]))};
}

ColorMix colorMixOf(NamedColor name) {
    ColorMix mix{};
    mix.at(3 + static_cast<std::size_t>(name)) = 1;
    return mix;
}

ColorMix readChannelColor(const Json& value) {
    const std::string& text = value.get_ref<const std::string&>();
    if (text.starts_with('#')) {
        return ownColor(text);
    }
    return colorMixOf(static_cast<NamedColor>(indexOf(colorNames, value)));
}

const std::vector<CueReader::Target> CueReader::elementTargets{
    {"position", Field::Position, ValueKind::Triple}, {"rotation", Field::Rotation, ValueKind::Triple},
    {"scale", Field::Scale, ValueKind::Triple},       {"spacing", Field::Spacing, ValueKind::Triple},
    {"twist", Field::Twist, ValueKind::Number},       {"radius", Field::Radius, ValueKind::Number},
    {"degrees", Field::Degrees, ValueKind::Number},   {"brightness", Field::Brightness, ValueKind::Number, true},
    {"glow", Field::Glow, ValueKind::Number, true},   {"color", Field::Color, ValueKind::Color},
};

const std::vector<CueReader::Target> CueReader::stageTargets{
    {"brightness", Field::Brightness, ValueKind::Number, true}, {"fogDensity", Field::FogDensity, ValueKind::Number},
    {"fogOffset", Field::FogOffset, ValueKind::Number},         {"fogFloor", Field::FogFloor, ValueKind::Number},
    {"fogHeight", Field::FogHeight, ValueKind::Number},
};

void CueReader::readNamedPaths(const Json& source) {
    assertThat(source.is_object());
    for (const auto& [name, points] : source.items()) {
        assertThat(!name.empty());
        namedPaths.emplace(name, readPath(points));
    }
}

CueReader::ValueKind CueReader::kindOfPoint(const Json& point) {
    assertThat(point.is_array() && point.size() >= 2);
    if (!point[1].is_number()) {
        return ValueKind::Color;
    }
    const auto word = std::ranges::find_if(point, [](const Json& part) { return part.is_string(); });
    const auto numbers = word - point.begin() - 1;
    assertThat(numbers == 1 || numbers == 3);
    if (numbers == 1) {
        return ValueKind::Number;
    }
    return ValueKind::Triple;
}

CueReader::Path CueReader::readPath(const Json& points) {
    assertThat(points.is_array() && !points.empty());
    Path path{
        .kind = kindOfPoint(points.front()),
        .lowest = std::numeric_limits<double>::infinity(),
        .firstPoint = pool.points.size(),
        .firstValue = pool.values.size(),
        .pointCount = points.size(),
    };
    for (const Json& point : points) {
        readPoint(point, path);
    }
    return path;
}

void CueReader::readPoint(const Json& point, Path& path) {
    assertThat(point.is_array() && point.size() >= 2);
    const bool isFirst = pool.points.size() == path.firstPoint;
    const double time = finiteNumber(point[0]);
    assertThat(isFirst || time >= path.lastTime);
    path.lastTime = time;
    PathPoint& target = pool.points.emplace_back();
    target.time = time;
    if (path.kind == ValueKind::Color) {
        readColorPoint(point[1], isFirst, path);
        readWay(point, 2, target);
        return;
    }
    const std::size_t width = widthOf(path.kind == ValueKind::Triple);
    assertThat(point.size() > width);
    path.lowest = std::min(path.lowest, finiteNumber(point[1]));
    for (std::size_t index = 1; index <= width; index++) {
        pool.values.push_back(toFloat(finiteNumber(point[index])));
    }
    readWay(point, 1 + width, target);
}

void CueReader::readColorPoint(const Json& colors, bool isFirst, Path& path) {
    std::size_t count = 0;
    if (colors.is_array()) {
        count = colors.size();
        assertThat(count > 0);
    }
    assertThat(isFirst || count == path.colors);
    path.colors = count;
    pool.values.push_back(colorIndex(colors, count));
}

// An easing, "spline", both or neither.
void CueReader::readWay(const Json& point, std::size_t firstWord, PathPoint& target) {
    for (std::size_t index = firstWord; index < point.size(); index++) {
        const std::string& word = point[index].get_ref<const std::string&>();
        if (word == "spline") {
            target.isSpline = true;
            continue;
        }
        const std::optional<Easing> easing = easingNamed(word);
        assertThat(easing && target.easing == Easing{});
        target.easing = *easing;
    }
}

ChannelColors CueReader::readColors(const Json& value, std::size_t channels) {
    ChannelColors colors;
    if (!value.is_array()) {
        colors.fill(readColor(value));
        return colors;
    }
    assertThat(channels > 0 && value.size() == channels && channels <= maxChannels);
    colors.fill({});
    std::ranges::transform(value, colors.begin(), readColor);
    return colors;
}

float CueReader::colorIndex(const Json& value, std::size_t channels) {
    const auto [known, isNew] = colorIndices.emplace(value.dump(), pool.colors.size());
    if (isNew) {
        pool.colors.push_back(readColors(value, channels));
    }
    return static_cast<float>(known->second);
}

CueList CueReader::readList(const Json& source, const Owner& owner) {
    assertThat(source.is_array());
    std::vector<TimedCue> cues;
    for (const Json& cue : source) {
        assertThat(cue.is_object());
        cues.push_back({.source = &cue, .beat = finiteNumber(cue.at("beat"))});
    }
    std::ranges::stable_sort(cues, {}, &TimedCue::beat);
    Collected own;
    Collected forEach;
    std::uint32_t order = 0;
    for (const TimedCue& cue : cues) {
        const Json* each = fieldOf(*cue.source, "each");
        Collected* collected = &own;
        if (owner.isGroup && each && *each == true) {
            collected = &forEach;
        }
        readCue(*cue.source, order++, owner, *collected);
    }
    return {.own = sorted(own), .forEach = sorted(forEach)};
}

CueReader::Timing CueReader::readTiming(const Json& source, const Owner& owner) {
    Timing timing{.beat = finiteNumber(source.at("beat"))};
    if (const Json* value = fieldOf(source, "duration")) {
        timing.duration = numberFromZero(*value);
    }
    if (const Json* value = fieldOf(source, "repeat")) {
        timing.runs = 1 + wholeNumber(*value, 0, mostRepeats);
    }
    if (const Json* value = fieldOf(source, "easing")) {
        const std::optional<Easing> easing = easingNamed(value->get_ref<const std::string&>());
        assertThat(easing.has_value());
        timing.easing = *easing;
    }
    if (owner.isStage) {
        return timing;
    }
    if (const Json* value = fieldOf(source, "delay")) {
        timing.delay = finiteNumber(*value);
    }
    if (const Json* value = fieldOf(source, "turn")) {
        assertThat(*value == "short");
        timing.turnsShort = true;
    }
    return timing;
}

void CueReader::readCue(const Json& source, std::uint32_t order, const Owner& owner, Collected& collected) {
    const Timing timing = readTiming(source, owner);
    const std::vector<Target>* targets = &elementTargets;
    if (owner.isStage) {
        targets = &stageTargets;
    }
    for (const Target& target : *targets) {
        const auto value = source.find(target.name);
        if (value == source.end()) {
            continue;
        }
        CueStep step = readTarget(*value, target, owner);
        step.beat = timing.beat;
        step.length = timing.duration.value_or(step.length);
        step.runs = timing.runs;
        step.order = order;
        step.easing = timing.easing;
        step.turnsShort = timing.turnsShort && target.field == Field::Rotation;
        collected[target.field].push_back({.delay = timing.delay, .step = step});
    }
}

CueStep CueReader::readTarget(const Json& value, const Target& target, const Owner& owner) {
    if (value.is_object() && value.contains("path")) {
        const auto named = namedPaths.find(value.at("path").get_ref<const std::string&>());
        assertThat(named != namedPaths.end());
        checkPath(named->second, target, owner);
        return stepAlong(named->second);
    }
    if (value.is_array() && !value.empty() && value.front().is_array()) {
        const Path path = readPath(value);
        checkPath(path, target, owner);
        return stepAlong(path);
    }
    return stepTo(value, target, owner);
}

void CueReader::checkPath(const Path& path, const Target& target, const Owner& owner) {
    assertThat(path.kind == target.kind);
    assertThat(path.colors == 0 || path.colors == owner.channels);
    assertThat(!target.isNeverNegative || path.lowest >= 0);
}

CueStep CueReader::stepAlong(const Path& path) const {
    return {
        .length = path.lastTime,
        .firstPoint = path.firstPoint,
        .firstValue = path.firstValue,
        .pointCount = static_cast<std::uint32_t>(path.pointCount),
        .goesFromHere = false,
    };
}

CueStep CueReader::stepTo(const Json& value, const Target& target, const Owner& owner) {
    const CueStep step{.firstValue = pool.values.size()};
    if (target.kind == ValueKind::Color) {
        pool.values.push_back(colorIndex(value, owner.channels));
        return step;
    }
    if (target.kind == ValueKind::Triple) {
        const Triple triple = tripleOf(value);
        pool.values.insert(pool.values.end(), triple.begin(), triple.end());
        return step;
    }
    const double number = finiteNumber(value);
    assertThat(!target.isNeverNegative || number >= 0);
    pool.values.push_back(toFloat(number));
    return step;
}

FieldCues CueReader::sortedCues(Field field, std::vector<DelayedStep> steps) {
    std::ranges::stable_sort(steps, {}, &DelayedStep::delay);
    FieldCues cues{.field = field};
    for (const auto& [delay, step] : steps) {
        if (cues.trains.empty() || cues.trains.back().delay != delay) {
            cues.trains.push_back({.firstStep = cues.steps.size(), .delay = delay});
        }
        cues.trains.back().stepCount++;
        cues.steps.push_back(step);
    }
    return cues;
}

std::vector<FieldCues> CueReader::sorted(const Collected& collected) {
    std::vector<FieldCues> result;
    for (const auto& [field, steps] : collected) {
        result.push_back(sortedCues(field, steps));
    }
    return result;
}

}
