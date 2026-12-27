#pragma once

#include "decoration/affine.hpp"
#include "decoration/cue_track.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

// A difficulty's own light show: pieces, shapes and groups that move with the song. The site's docs/elements.md
// describes the format. All places are as the site has them: x to the right, y up, and notes come from negative z.
namespace autochart {

// Pieces first, then ready-made shapes.
inline constexpr std::array<std::string_view, 35> elementKinds{
    "dot",          "line",    "bar",      "plate",  "floor",   "triangle",    "disc",     "box",        "sphere",
    "cylinder",     "capsule", "arc",      "corner", "neonBar", "searchlight", "ring",     "splitRing",  "hexagon",
    "neonTriangle", "star",    "diamond",  "cube",   "helix",   "wave",        "arch",     "chevrons",   "equalizer",
    "laserFan",     "panel",   "crystals", "orb",    "portal",  "wings",       "uploaded", "stageObject"};

inline constexpr std::size_t pieceKindCount = 13;
// Everything the mod has the shape of.
inline constexpr std::size_t builtInKindCount = 33;
inline constexpr std::size_t uploadedKind = 33;
inline constexpr std::size_t stageObjectKind = 34;

constexpr std::size_t kindNamed(std::string_view name) {
    return static_cast<std::size_t>(std::ranges::find(elementKinds, name) - elementKinds.begin());
}

enum class Look : std::uint8_t { Light, Lamp, Solid, Glass };
inline constexpr std::size_t lookCount = 4;

enum class ArrangementType : std::uint8_t { Single, Row, Ring, Fan };
enum class MirrorType : std::uint8_t { None, Same, Swapped };
enum class MotionType : std::uint8_t { Still, Spin, Sway, Float, Rings, LeftLasers, RightLasers };
enum class EffectType : std::uint8_t { Steady, Pulse, Breathe, Chase, Sweep, Flow };

struct Arrangement {
    ArrangementType type = ArrangementType::Single;
    int count = 4;
    Triple spacing{0, 0, -4};
    float twist = 0;
    float radius = 3;
    float degrees = 360;
};

struct Motion {
    MotionType type = MotionType::Still;
    Axis axis = Axis::Z;
    float speed = 0.25f;
    float amount = 20;
    bool isEachByItself = true;
};

struct AlwaysLit {};
struct LightEventId {
    int type;
};
struct LightGroupId {
    int id;
};
using LightDriver = std::variant<AlwaysLit, LightEventId, LightGroupId>;

struct Channel {
    LightDriver light;
    ColorMix color{};
    float brightness = 1;
    float rest = 0;
    EffectType effect = EffectType::Steady;
    float speed = 0.5f;
    float offset = 0;
};

enum class Field : std::uint8_t {
    Position,
    Rotation,
    Scale,
    Spacing,
    Twist,
    Radius,
    Degrees,
    Brightness,
    Glow,
    Color,
    FogDensity,
    FogOffset,
    FogFloor,
    FogHeight,
};

// What a list of cues does to one field, sorted by delay and then by beat.
struct FieldCues {
    // Those with the same delay.
    struct Train {
        std::size_t firstStep = 0;
        std::size_t stepCount = 0;
        // From copy to copy or from member to member. Below 0 the last one goes first.
        double delay = 0;
    };

    Field field = Field::Position;
    std::vector<CueStep> steps;
    std::vector<Train> trains;
};

struct CueList {
    std::vector<FieldCues> own;
    // Of a group: what goes to each member instead.
    std::vector<FieldCues> forEach;
};

enum class FindPlace : std::uint8_t { Whole, Start, End, Anywhere };

// What an element of the kind stageObject stands for.
struct StageSearch {
    std::string path;
    FindPlace place = FindPlace::Whole;
    // Copies that stand for it instead of the original.
    std::optional<int> duplicates;
    // Whether its lamps take the colour and brightness of the element.
    bool isRelit = false;
};

struct LightElement {
    // Index into elementKinds.
    std::size_t kind = 0;
    Look look = Look::Light;
    // A stage object keeps its own where they are missing.
    std::optional<Triple> position;
    std::optional<Triple> rotation;
    std::optional<Triple> scale;
    std::optional<float> brightness;
    std::optional<float> glow;
    // Instead of the channels' own.
    std::optional<ChannelColors> color;
    std::vector<Channel> channels;
    Arrangement arrangement;
    MirrorType mirror = MirrorType::None;
    Motion motion;
    CueList cues;
    StageSearch stage;
};

// Something that is in a group from one beat on and before another.
struct Membership {
    // Elements come first, then groups.
    std::size_t thing = 0;
    double from = -std::numeric_limits<double>::infinity();
    double to = std::numeric_limits<double>::infinity();

    bool contains(double beat) const {
        return beat >= from && beat < to;
    }
    bool operator==(const Membership&) const = default;
};

enum class MemberOrder : std::uint8_t { Listed, Middle, Distance, Random };

struct ElementGroup {
    std::vector<Membership> members;
    Triple position{};
    Triple rotation{};
    Triple scale{1, 1, 1};
    Triple pivot{};
    float brightness = 1;
    float glow = 1;
    std::optional<ChannelColors> color;
    Motion motion;
    MemberOrder order = MemberOrder::Listed;
    std::uint32_t seed = 0;
    CueList cues;
};

struct ElementShow {
    std::vector<LightElement> elements;
    // Each holds only elements and groups before it.
    std::vector<ElementGroup> groups;
    // Brightness and fog.
    std::vector<FieldCues> stage;
    PathPool paths;

    bool isEmpty() const {
        return elements.empty() && stage.empty();
    }
};

// Stands in a file instead of a show: the difficulty that has the same one, by its beatmap file without ".dat".
struct SharedShow {
    std::string beatmap;
};

using ShowFile = std::variant<ElementShow, SharedShow>;

inline constexpr std::size_t mostShowBytes = 64'000'000;

// Throws UserError if the site would refuse the file.
ShowFile readShow(std::string_view file);

constexpr bool isPiece(std::size_t kind) {
    return kind < pieceKindCount;
}

int copiesOnOneSide(const LightElement& element);
int copyCount(const LightElement& element);

}
