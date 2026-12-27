#include "decoration/show_scene.hpp"

#include "group_nodes.hpp"
#include "member_order.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace autochart {
namespace {

const DrivenLight noDriver{.rgb = {0, 0, 0}, .strength = 1};

// By thing: the cues that groups give to it.
using GivenCues = std::vector<std::vector<CueSource>>;

GivenCues givenCues(const ElementShow& show) {
    GivenCues given(show.elements.size() + show.groups.size());
    for (const ElementGroup& group : show.groups) {
        if (group.cues.forEach.empty()) {
            continue;
        }
        const MemberRanks ranks = memberRanks(show, group);
        for (const auto& [thing, rank] : ranks.members) {
            given[thing].push_back({.cues = &group.cues.forEach, .rank = rank, .count = ranks.count});
        }
    }
    return given;
}

bool hasDelays(const std::vector<FieldCues>& cues) {
    return std::ranges::any_of(cues, [](const FieldCues& field) {
        return std::ranges::any_of(field.trains, [](const FieldCues::Train& train) { return train.delay != 0; });
    });
}

ChannelColors colorsOf(const LightElement& element) {
    ChannelColors colors = element.color.value_or(ChannelColors{});
    for (std::size_t channel = 0; !element.color && channel < element.channels.size(); channel++) {
        colors.at(channel) = element.channels[channel].color;
    }
    return colors;
}

// A stage object only has what the show says about it.
FieldValues restOf(const LightElement& element) {
    const Arrangement& arrangement = element.arrangement;
    FieldValues rest{
        .position = element.position.value_or(Triple{}),
        .rotation = element.rotation.value_or(Triple{}),
        .scale = element.scale.value_or(Triple{1, 1, 1}),
        .spacing = arrangement.spacing,
        .twist = arrangement.twist,
        .radius = arrangement.radius,
        .degrees = stepDegrees(arrangement.degrees, copiesOnOneSide(element)),
        .brightness = element.brightness.value_or(1),
        .glow = element.glow.value_or(1),
        .color = colorsOf(element),
    };
    if (element.kind != stageObjectKind) {
        rest.given = ~0U;
        return rest;
    }
    rest.setGiven(Field::Position, element.position.has_value());
    rest.setGiven(Field::Rotation, element.rotation.has_value());
    rest.setGiven(Field::Scale, element.scale.has_value());
    rest.setGiven(Field::Brightness, element.brightness.has_value());
    rest.setGiven(Field::Glow, element.glow.has_value());
    rest.setGiven(Field::Color, element.color.has_value());
    return rest;
}

// The square metres of a thing one metre large, as the mean of what is seen from its three sides.
float areaOf(const Affine& matrix) {
    const auto [x, y, z] = sidesOf(matrix);
    return (x * y + y * z + x * z) / 3;
}

// Rows and fans are centred, except that a row into the distance starts at the element.
Affine arranged(ArrangementType type, const FieldValues& now, const CopyPlace& copy) {
    const auto place = static_cast<float>(copy.index);
    const float middle = static_cast<float>(copy.count - 1) / 2;
    const auto [x, y, z] = now.spacing;
    switch (type) {
        case ArrangementType::Single:
            return unmoved;
        case ArrangementType::Row:
            return moved({x * (place - middle), y * place, z * place}) * turned(Axis::Z, now.twist * place);
        case ArrangementType::Ring:
            return turned(Axis::Z, now.degrees * place) * moved({0, now.radius, 0});
        case ArrangementType::Fan:
            return turned(Axis::Z, now.degrees * (middle - place));
    }
    return unmoved;
}

std::optional<float> firstNumber(const std::optional<CueTrack<1>>& track) {
    if (!track || !track->value()) {
        return std::nullopt;
    }
    return track->value()->front();
}

bool hasSameColors(const StageLights& first, const StageLights& second) {
    return first.left == second.left && first.right == second.right && first.white == second.white && first.leftBoost == second.leftBoost &&
           first.rightBoost == second.rightBoost;
}

// The brightness and the fog of the whole stage.
class MoodTracks {
public:
    MoodTracks(const std::vector<FieldCues>& cues) {
        for (const FieldCues& field : cues) {
            std::vector<StepTrain> trains;
            for (const FieldCues::Train& train : field.trains) {
                trains.push_back({.steps = field.steps.data() + train.firstStep, .count = train.stepCount});
            }
            trackOf(field.field).emplace(std::nullopt, std::move(trains), CueTrack<1>::Rules{});
        }
    }

    void update(double beat, const PathPool& paths, StageMood& mood) {
        for (std::optional<CueTrack<1>>& track : tracks) {
            if (track) {
                track->update(beat, paths);
            }
        }
        mood.brightness = std::clamp(firstNumber(trackOf(Field::Brightness)).value_or(1), 0.0f, 1.0f);
        mood.fogDensity = firstNumber(trackOf(Field::FogDensity));
        mood.fogOffset = firstNumber(trackOf(Field::FogOffset));
        mood.fogFloor = firstNumber(trackOf(Field::FogFloor));
        mood.fogHeight = firstNumber(trackOf(Field::FogHeight));
    }

private:
    std::optional<CueTrack<1>>& trackOf(Field field) {
        return tracks.at(static_cast<std::size_t>(field));
    }

    // By Field.
    std::array<std::optional<CueTrack<1>>, static_cast<std::size_t>(Field::FogHeight) + 1> tracks;
};

}

class ShowScene::Player {
public:
    Player(ElementShow wholeShow, bool isCalm)
        : show(std::move(wholeShow)), isCalm(isCalm), given(givenCues(show)), nodes(show, groupCues(), isCalm), moodTracks(show.stage) {
        for (std::size_t element = 0; element < show.elements.size(); element++) {
            addElement(element);
        }
    }

    void update(const SongMoment& songMoment, const StageLights& stageLights, const StageTurns& stageTurns) {
        moment = songMoment;
        turns = &stageTurns;
        isRepainted = !hasSameColors(lights, stageLights);
        lights = stageLights;
        nodes.update(moment.beat, stageTurns);
        for (std::size_t index = 0; index < copies.size(); index++) {
            settle(sources[index], copies[index]);
        }
        for (std::size_t index = 0; index < parts.size(); index++) {
            settlePart(partSources[index], parts[index]);
        }
        moodTracks.update(moment.beat, show.paths, mood);
    }

    ElementShow show;
    std::vector<ShownCopy> copies;
    std::vector<StagePart> parts;
    StageMood mood;

private:
    // What an element's copy is made of.
    struct CopySource {
        const LightElement* element;
        std::size_t fields;
        std::optional<std::size_t> node;
        CopyPlace place;
        bool isAcross = false;
        // Whether left and right are swapped.
        bool isSwapped = false;
        // Whether its light changes without a cue.
        bool isLively = false;
        std::uint32_t seenPlace = 0;
        std::uint32_t seenLight = 0;
        std::uint32_t seenNodePlace = 0;
        std::uint32_t seenNodeLight = 0;
    };

    GivenCues groupCues() const {
        return {given.begin() + static_cast<std::ptrdiff_t>(show.elements.size()), given.end()};
    }

    // Copies share their fields, unless a delay goes through them. Returns those of the first copy.
    std::size_t addFields(std::size_t index) {
        const LightElement& element = show.elements[index];
        const auto count = static_cast<std::size_t>(copiesOnOneSide(element));
        std::size_t different = 1;
        if (hasDelays(element.cues.own)) {
            different = count;
        }
        const std::size_t first = fields.size();
        for (std::size_t copy = 0; copy < different; copy++) {
            std::vector<CueSource> all{{.cues = &element.cues.own, .rank = copy, .count = count}};
            all.insert(all.end(), given[index].begin(), given[index].end());
            fields.emplace_back(restOf(element), all, ThingFields::Rules{.isCalm = isCalm, .copies = static_cast<int>(count)});
        }
        return first;
    }

    void addElement(std::size_t index) {
        const LightElement& element = show.elements[index];
        const std::size_t firstFields = addFields(index);
        const bool sharesFields = fields.size() == firstFields + 1;
        const std::optional<std::size_t> node = nodes.nodeOf(index);
        const int count = copiesOnOneSide(element);
        for (int copy = 0; copy < copyCount(element); copy++) {
            CopySource source{.element = &element, .fields = firstFields, .node = node, .place = {.index = copy % count, .count = count}};
            if (!sharesFields) {
                source.fields += static_cast<std::size_t>(source.place.index);
            }
            source.isAcross = copy >= count;
            addCopy(index, source);
        }
    }

    void addCopy(std::size_t index, CopySource source) {
        const LightElement& element = *source.element;
        if (element.kind == stageObjectKind) {
            partSources.push_back(source);
            parts.push_back({.element = index, .copy = source.place.index});
            return;
        }
        source.isSwapped = source.isAcross && element.mirror == MirrorType::Swapped;
        source.isLively = std::ranges::any_of(element.channels, [](const Channel& channel) {
            return channel.effect != EffectType::Steady || !std::holds_alternative<AlwaysLit>(channel.light);
        });
        sources.push_back(source);
        copies.push_back({.kind = element.kind, .look = element.look, .channelCount = element.channels.size()});
    }

    const GroupState& around(const CopySource& source) const {
        static const GroupState nothing{};
        if (!source.node) {
            return nothing;
        }
        return nodes.state(*source.node);
    }

    void settle(CopySource& source, ShownCopy& copy) {
        ThingFields& own = fields[source.fields];
        own.updateLight(moment.beat, show.paths);
        copy.brightness = std::max(0.0f, own.values().brightness) * around(source).brightness;
        if (copy.brightness <= 0) {
            copy.brightness = 0;
            return;
        }
        settlePlace(source, copy);
        if (copy.area == 0 || !isFinite(copy.matrix)) {
            copy.brightness = 0;
            return;
        }
        settleLight(source, copy);
    }

    void settlePlace(CopySource& source, ShownCopy& copy) {
        ThingFields& own = fields[source.fields];
        own.updatePlace(moment.beat, show.paths);
        const GroupState& group = around(source);
        const bool movesByItself = source.element->motion.type != MotionType::Still && !isCalm;
        if (!movesByItself && source.seenPlace == own.placeVersion() && source.seenNodePlace == group.placeVersion) {
            return;
        }
        source.seenPlace = own.placeVersion();
        source.seenNodePlace = group.placeVersion;
        copy.matrix = ownPlace(source, own.values(), movesByItself);
        if (source.isAcross) {
            copy.matrix = acrossTheLane * copy.matrix;
        }
        if (source.node) {
            copy.matrix = group.world * copy.matrix;
        }
        copy.area = areaOf(copy.matrix);
        copy.placeVersion++;
    }

    Affine ownPlace(const CopySource& source, const FieldValues& now, bool movesByItself) const {
        const LightElement& element = *source.element;
        const ArrangementType arrangement = element.arrangement.type;
        if (!movesByItself && arrangement == ArrangementType::Single) {
            return standing(now.position, now.rotation, now.scale);
        }
        Affine place = standing(now.position, now.rotation, {1, 1, 1});
        if (movesByItself && !element.motion.isEachByItself) {
            place = place * movement(element.motion, moment.beat, {}, *turns);
        }
        if (arrangement != ArrangementType::Single) {
            place = place * arranged(arrangement, now, source.place);
        }
        if (movesByItself && element.motion.isEachByItself) {
            place = place * movement(element.motion, moment.beat, source.place, *turns);
        }
        return place * scaled(now.scale);
    }

    void settleLight(CopySource& source, ShownCopy& copy) {
        const ThingFields& own = fields[source.fields];
        const GroupState& group = around(source);
        const bool isSame = source.seenLight == own.lightVersion() && source.seenNodeLight == group.lightVersion;
        if (isSame && !isRepainted && !source.isLively) {
            return;
        }
        source.seenLight = own.lightVersion();
        source.seenNodeLight = group.lightVersion;
        copy.lightVersion++;
        copy.glow = std::max(0.0f, own.values().glow) * group.glow;
        for (std::size_t channel = 0; channel < copy.channelCount; channel++) {
            copy.channels.at(channel) = shineOf(source, copy, channel);
        }
        if (copy.channelCount == 1) {
            copy.channels[1] = copy.channels[0];
        }
    }

    ChannelShine shineOf(const CopySource& source, const ShownCopy& copy, std::size_t number) const {
        const Channel& channel = source.element->channels[number];
        const std::optional<ColorMix>& groupColor = around(source).color;
        const ColorMix* mix = &fields[source.fields].values().color.at(number);
        if (groupColor) {
            mix = &*groupColor;
        }
        const DrivenLight driven = drivenLight(channel, lights, source.place.index, source.isSwapped);
        ChannelShine shine{.rgb = mixedColor(*mix, driven, lights, source.isSwapped)};
        float level = channel.brightness * copy.brightness;
        if (!isCalm) {
            const float run = runOf(channel, moment);
            level *= copyLevel(channel.effect, run, source.place);
            shine.effect = shapeEffectOf(channel.effect);
            if (shine.effect != ShapeEffect::None) {
                shine.run = run;
            }
        }
        std::ranges::for_each(shine.rgb, [&](float& part) { part *= level; });
        return shine;
    }

    void settlePart(const CopySource& source, StagePart& part) {
        ThingFields& own = fields[source.fields];
        own.updatePlace(moment.beat, show.paths);
        own.updateLight(moment.beat, show.paths);
        const FieldValues& now = own.values();
        const GroupState& group = around(source);
        part.position = ifGiven(now, Field::Position, now.position);
        part.rotation = ifGiven(now, Field::Rotation, now.rotation);
        part.scale = ifGiven(now, Field::Scale, now.scale);
        part.around = group.world;
        part.brightness = std::nullopt;
        if (now.has(Field::Brightness) || group.saysBrightness) {
            part.brightness = std::max(0.0f, now.brightness) * group.brightness;
        }
        part.glow = std::nullopt;
        if (now.has(Field::Glow) || group.glow != 1) {
            part.glow = std::max(0.0f, now.glow) * group.glow;
        }
        part.color = std::nullopt;
        if (group.color) {
            part.color = mixedColor(*group.color, noDriver, lights, false);
        } else if (now.has(Field::Color)) {
            part.color = mixedColor(now.color.front(), noDriver, lights, false);
        }
    }

    static std::optional<Triple> ifGiven(const FieldValues& now, Field field, const Triple& value) {
        if (!now.has(field)) {
            return std::nullopt;
        }
        return value;
    }

    bool isCalm;
    GivenCues given;
    GroupNodes nodes;
    MoodTracks moodTracks;
    std::vector<ThingFields> fields;
    // Of each of the copies and of the parts.
    std::vector<CopySource> sources;
    std::vector<CopySource> partSources;
    SongMoment moment;
    StageLights lights;
    const StageTurns* turns = nullptr;
    bool isRepainted = true;
};

ShowScene::ShowScene(ElementShow show, bool isCalm) : player(std::make_unique<Player>(std::move(show), isCalm)) {}
ShowScene::~ShowScene() = default;
ShowScene::ShowScene(ShowScene&&) noexcept = default;
ShowScene& ShowScene::operator=(ShowScene&&) noexcept = default;

void ShowScene::update(const SongMoment& moment, const StageLights& lights, const StageTurns& turns) {
    player->update(moment, lights, turns);
}

const ElementShow& ShowScene::show() const {
    return player->show;
}

std::span<const ShownCopy> ShowScene::copies() const {
    return player->copies;
}

std::span<const StagePart> ShowScene::stageParts() const {
    return player->parts;
}

const StageMood& ShowScene::stageMood() const {
    return player->mood;
}

}
