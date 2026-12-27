#pragma once

#include "decoration/element_placement.hpp"
#include "thing_fields.hpp"

#include <map>
#include <utility>

namespace autochart {

// From its first beat to before its last one.
struct Span {
    double from = -std::numeric_limits<double>::infinity();
    double to = std::numeric_limits<double>::infinity();

    auto operator<=>(const Span&) const = default;
};

// What the groups a thing is in make of it together.
struct GroupState {
    Affine world = unmoved;
    float brightness = 1;
    float glow = 1;
    // Replaces that of the members.
    std::optional<ColorMix> color;
    // Whether any of the groups says how bright the members are.
    bool saysBrightness = false;
    // They grow whenever something may have changed.
    std::uint32_t placeVersion = 0;
    std::uint32_t lightVersion = 0;
};

// All groups of a show, and a node for every set of groups something is in, so that all things in the same groups
// share the work. The show has to outlive it.
class GroupNodes {
public:
    // given holds, for every group, the cues of the groups it is in.
    GroupNodes(const ElementShow& show, const std::vector<std::vector<CueSource>>& given, bool isCalm);

    // The number of the node for an element. None if it is in no group.
    std::optional<std::size_t> nodeOf(std::size_t element);

    void update(double beat, const StageTurns& turns);

    const GroupState& state(std::size_t node) const {
        return nodes[node].state;
    }

private:
    // By the number of the group.
    using Memberships = std::map<std::size_t, std::vector<Span>>;
    using NodeKey = std::pair<std::pair<std::optional<std::size_t>, std::size_t>, std::vector<Span>>;

    // A group with what its own cues make of it.
    struct MovingGroup {
        const ElementGroup* group;
        ThingFields fields;
        Affine matrix = unmoved;
        std::uint32_t version = 0;
        std::uint32_t settledPlace = 0;
    };

    // One group and everything around it.
    struct Node {
        // Stands before it.
        std::optional<std::size_t> parent;
        std::size_t group;
        std::vector<Span> spans;
        bool isInside = false;
        // Versions of what it was last made of.
        std::uint32_t groupPlace = 0;
        std::uint32_t groupLight = 0;
        std::uint32_t parentPlace = 0;
        std::uint32_t parentLight = 0;
        GroupState state;
    };

    void collectMemberships();
    static void addAbove(Memberships& own, const Memberships& above, const Span& span);
    void updateGroup(MovingGroup& group, double beat, const StageTurns& turns) const;
    void updateNode(Node& node, double beat);
    void settlePlace(Node& node, const GroupState& around) const;
    void settleLight(Node& node, const GroupState& around) const;

    const ElementShow& show;
    bool isCalm;
    // By thing: all groups it is in, directly or through others.
    std::vector<Memberships> memberships;
    std::vector<MovingGroup> groups;
    std::vector<Node> nodes;
    std::map<NodeKey, std::size_t> known;
};

}
