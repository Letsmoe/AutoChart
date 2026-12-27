#include "group_nodes.hpp"

#include <ranges>

namespace autochart {
namespace {

const GroupState noGroup{};

bool isAlways(const std::vector<Span>& spans) {
    return spans.size() == 1 && spans.front() == Span{};
}

std::vector<Span> within(const std::vector<Span>& spans, const Span& limit) {
    std::vector<Span> result;
    for (const Span& span : spans) {
        const Span shared{.from = std::max(span.from, limit.from), .to = std::min(span.to, limit.to)};
        if (shared.from < shared.to) {
            result.push_back(shared);
        }
    }
    return result;
}

void addSpans(std::map<std::size_t, std::vector<Span>>& memberships, std::size_t group, const std::vector<Span>& spans) {
    if (spans.empty()) {
        return;
    }
    std::vector<Span>& known = memberships[group];
    if (isAlways(known)) {
        return;
    }
    if (isAlways(spans)) {
        known = spans;
        return;
    }
    known.insert(known.end(), spans.begin(), spans.end());
}

FieldValues restOf(const ElementGroup& group) {
    FieldValues rest{
        .position = group.position,
        .rotation = group.rotation,
        .scale = group.scale,
        .brightness = group.brightness,
        .glow = group.glow,
        .color = group.color.value_or(ChannelColors{}),
    };
    for (const Field field : {Field::Position, Field::Rotation, Field::Scale, Field::Brightness, Field::Glow}) {
        rest.setGiven(field, true);
    }
    rest.setGiven(Field::Color, group.color.has_value());
    return rest;
}

}

GroupNodes::GroupNodes(const ElementShow& show, const std::vector<std::vector<CueSource>>& given, bool isCalm)
    : show(show), isCalm(isCalm) {
    groups.reserve(show.groups.size());
    for (std::size_t index = 0; index < show.groups.size(); index++) {
        const ElementGroup& group = show.groups[index];
        std::vector<CueSource> sources{{.cues = &group.cues.own}};
        sources.insert(sources.end(), given[index].begin(), given[index].end());
        groups.push_back({.group = &group, .fields = ThingFields(restOf(group), sources, {.isCalm = isCalm})});
    }
    collectMemberships();
}

// From the outside in, so that what a group is in is complete before its members ask for it.
void GroupNodes::collectMemberships() {
    memberships.resize(show.elements.size() + show.groups.size());
    for (std::size_t index = show.groups.size(); index-- > 0;) {
        const Memberships& above = memberships[show.elements.size() + index];
        for (const Membership& member : show.groups[index].members) {
            const Span span{.from = member.from, .to = member.to};
            addSpans(memberships[member.thing], index, within({Span{}}, span));
            addAbove(memberships[member.thing], above, span);
        }
    }
}

// The groups that a member is in through one of them.
void GroupNodes::addAbove(Memberships& own, const Memberships& above, const Span& span) {
    for (const auto& [group, spans] : above) {
        addSpans(own, group, within(spans, span));
    }
}

std::optional<std::size_t> GroupNodes::nodeOf(std::size_t element) {
    std::optional<std::size_t> node;
    for (const auto& [group, spans] : std::views::reverse(memberships[element])) {
        const auto [found, isNew] = known.emplace(NodeKey{{node, group}, spans}, nodes.size());
        if (isNew) {
            nodes.push_back({.parent = node, .group = group, .spans = spans});
        }
        node = found->second;
    }
    return node;
}

void GroupNodes::update(double beat, const StageTurns& turns) {
    for (MovingGroup& group : groups) {
        updateGroup(group, beat, turns);
    }
    for (Node& node : nodes) {
        updateNode(node, beat);
    }
}

void GroupNodes::updateGroup(MovingGroup& moving, double beat, const StageTurns& turns) const {
    const ElementGroup& group = *moving.group;
    ThingFields& fields = moving.fields;
    fields.updatePlace(beat, show.paths);
    fields.updateLight(beat, show.paths);
    const bool movesByItself = group.motion.type != MotionType::Still && !isCalm;
    if (!movesByItself && moving.settledPlace == fields.placeVersion()) {
        return;
    }
    moving.settledPlace = fields.placeVersion();
    moving.version++;
    const FieldValues& now = fields.values();
    const Triple pivoted{now.position[0] + group.pivot[0], now.position[1] + group.pivot[1], now.position[2] + group.pivot[2]};
    const Affine fromPivot = moved({-group.pivot[0], -group.pivot[1], -group.pivot[2]});
    if (!movesByItself) {
        moving.matrix = standing(pivoted, now.rotation, now.scale) * fromPivot;
        return;
    }
    moving.matrix = standing(pivoted, now.rotation, {1, 1, 1}) * movement(group.motion, beat, {}, turns) * scaled(now.scale) * fromPivot;
}

void GroupNodes::updateNode(Node& node, double beat) {
    const MovingGroup& group = groups[node.group];
    const GroupState* around = &noGroup;
    if (node.parent) {
        around = &nodes[*node.parent].state;
    }
    const bool isInside = std::ranges::any_of(node.spans, [&](const Span& span) { return beat >= span.from && beat < span.to; });
    const bool isNew = node.state.placeVersion == 0;
    const bool hasSwitched = isNew || isInside != node.isInside;
    node.isInside = isInside;
    if (hasSwitched || node.groupPlace != group.version || node.parentPlace != around->placeVersion) {
        settlePlace(node, *around);
    }
    if (hasSwitched || node.groupLight != group.fields.lightVersion() || node.parentLight != around->lightVersion) {
        settleLight(node, *around);
    }
}

void GroupNodes::settlePlace(Node& node, const GroupState& around) const {
    const MovingGroup& group = groups[node.group];
    node.groupPlace = group.version;
    node.parentPlace = around.placeVersion;
    node.state.placeVersion++;
    node.state.world = around.world;
    if (node.isInside) {
        node.state.world = around.world * group.matrix;
    }
}

// The outermost colour counts, which is that of the last group in the file.
void GroupNodes::settleLight(Node& node, const GroupState& around) const {
    const ThingFields& fields = groups[node.group].fields;
    GroupState& state = node.state;
    node.groupLight = fields.lightVersion();
    node.parentLight = around.lightVersion;
    state.lightVersion++;
    state.brightness = around.brightness;
    state.glow = around.glow;
    state.color = around.color;
    state.saysBrightness = around.saysBrightness;
    if (!node.isInside) {
        return;
    }
    const FieldValues& now = fields.values();
    state.brightness *= std::max(0.0f, now.brightness);
    state.glow *= std::max(0.0f, now.glow);
    state.saysBrightness = state.saysBrightness || fields.hasBrightnessCues() || now.brightness != 1;
    if (!state.color && now.has(Field::Color)) {
        state.color = now.color.front();
    }
}

}
