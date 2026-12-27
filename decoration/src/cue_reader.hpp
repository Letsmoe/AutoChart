#pragma once

#include "autochart/errors.hpp"
#include "decoration/light_elements.hpp"

#include <nlohmann/json.hpp>

#include <map>
#include <string>
#include <unordered_map>

// Reads what elements, groups and the stage have in common. Everything throws UserError or a Json::exception for
// what the site would refuse.
namespace autochart {

using Json = nlohmann::json;

inline constexpr std::size_t mostNameLength = 100;

inline void assertThat(bool condition) {
    if (!condition) {
        throw UserError("The light show of this level cannot be read");
    }
}

template <std::size_t count>
std::size_t indexOf(const std::array<std::string_view, count>& names, const Json& name) {
    const auto found = std::ranges::find(names, std::string_view(name.get_ref<const std::string&>()));
    assertThat(found != names.end());
    return static_cast<std::size_t>(found - names.begin());
}

// Null if the object does not have it.
const Json* fieldOf(const Json& object, const char* name);

double finiteNumber(const Json& value);
double numberFromZero(const Json& value);
double wholeNumber(const Json& value, double minimum, double maximum);
// Numbers that are too large for a float become its largest one.
float toFloat(double number);
Triple tripleOf(const Json& value);

ColorMix colorMixOf(NamedColor name);
// Channels may also take the colour of the light they follow.
ColorMix readChannelColor(const Json& value);

class CueReader {
public:
    struct Owner {
        // How many colours a list needs. 0 if there must not be a list.
        std::size_t channels = 0;
        bool isGroup = false;
        bool isStage = false;
    };

    // Everything that is read goes to the pool.
    explicit CueReader(PathPool& pool) : pool(pool) {}

    void readNamedPaths(const Json& source);
    CueList readList(const Json& source, const Owner& owner);
    // One for all channels, or a list with one for each.
    static ChannelColors readColors(const Json& value, std::size_t channels);

private:
    enum class ValueKind { Number, Triple, Color };

    struct Target {
        std::string_view name;
        Field field;
        ValueKind kind;
        bool isNeverNegative = false;
    };

    struct Path {
        ValueKind kind = ValueKind::Number;
        // In each point, if they are lists.
        std::size_t colors = 0;
        double lowest = 0;
        double lastTime = 0;
        std::size_t firstPoint = 0;
        std::size_t firstValue = 0;
        std::size_t pointCount = 0;
    };

    // What a cue says about all of its fields.
    struct Timing {
        double beat = 0;
        std::optional<double> duration;
        double runs = 1;
        double delay = 0;
        Easing easing;
        bool turnsShort = false;
    };

    struct TimedCue {
        const Json* source;
        double beat;
    };

    // Steps with their delays, by field.
    struct DelayedStep {
        double delay;
        CueStep step;
    };
    using Collected = std::map<Field, std::vector<DelayedStep>>;

    static const std::vector<Target> elementTargets;
    static const std::vector<Target> stageTargets;

    static ValueKind kindOfPoint(const Json& point);
    static FieldCues sortedCues(Field field, std::vector<DelayedStep> steps);
    static std::vector<FieldCues> sorted(const Collected& collected);
    static void checkPath(const Path& path, const Target& target, const Owner& owner);

    Path readPath(const Json& points);
    void readPoint(const Json& point, Path& path);
    void readColorPoint(const Json& colors, bool isFirst, Path& path);
    static void readWay(const Json& point, std::size_t firstWord, PathPoint& target);
    static Timing readTiming(const Json& source, const Owner& owner);
    void readCue(const Json& source, std::uint32_t order, const Owner& owner, Collected& collected);
    CueStep readTarget(const Json& value, const Target& target, const Owner& owner);
    CueStep stepAlong(const Path& path) const;
    CueStep stepTo(const Json& value, const Target& target, const Owner& owner);
    float colorIndex(const Json& value, std::size_t channels);

    PathPool& pool;
    std::unordered_map<std::string, Path> namedPaths;
    // Of the colours in the pool.
    std::unordered_map<std::string, std::size_t> colorIndices;
};

}
