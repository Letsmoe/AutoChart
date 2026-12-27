#include "thing_fields.hpp"

namespace autochart {
namespace {

// The fields of elements and groups; the others are the stage's.
constexpr std::array elementFields{Field::Position, Field::Rotation, Field::Scale,      Field::Spacing, Field::Twist,
                                   Field::Radius,   Field::Degrees,  Field::Brightness, Field::Glow,    Field::Color};

using ColorNumbers = std::array<float, colorWidth>;

Triple& tripleOf(FieldValues& values, Field field) {
    if (field == Field::Rotation) {
        return values.rotation;
    }
    if (field == Field::Scale) {
        return values.scale;
    }
    if (field == Field::Spacing) {
        return values.spacing;
    }
    return values.position;
}

float& numberOf(FieldValues& values, Field field) {
    if (field == Field::Twist) {
        return values.twist;
    }
    if (field == Field::Radius) {
        return values.radius;
    }
    if (field == Field::Degrees) {
        return values.degrees;
    }
    if (field == Field::Glow) {
        return values.glow;
    }
    return values.brightness;
}

ColorNumbers numbersOf(const ChannelColors& colors) {
    ColorNumbers numbers;
    std::copy_n(colors.front().data(), colorWidth, numbers.begin());
    return numbers;
}

double startOffset(double delay, const CueSource& source) {
    if (delay < 0) {
        return -delay * static_cast<double>(source.count - 1 - source.rank);
    }
    return delay * static_cast<double>(source.rank);
}

std::vector<StepTrain> trainsOf(Field field, const std::vector<CueSource>& sources) {
    std::vector<StepTrain> trains;
    for (std::size_t rank = 0; rank < sources.size(); rank++) {
        const CueSource& source = sources[rank];
        const auto cues = std::ranges::find(*source.cues, field, &FieldCues::field);
        if (cues == source.cues->end()) {
            continue;
        }
        for (const FieldCues::Train& train : cues->trains) {
            trains.push_back({.steps = cues->steps.data() + train.firstStep,
                              .count = train.stepCount,
                              .delay = startOffset(train.delay, source),
                              .rank = rank});
        }
    }
    return trains;
}

template <typename Value>
std::optional<Value> restOf(const FieldValues& rest, Field field, const Value& value) {
    if (!rest.has(field)) {
        return std::nullopt;
    }
    return value;
}

template <typename Tracks, typename Take>
bool updateAll(Tracks& tracks, double beat, const PathPool& paths, const Take& take) {
    bool hasChanged = false;
    for (auto& track : tracks) {
        if (track.track.update(beat, paths)) {
            take(track);
            hasChanged = true;
        }
    }
    return hasChanged;
}

}

void FieldValues::setGiven(Field field, bool isGiven) {
    const std::uint32_t bit = 1U << static_cast<unsigned>(field);
    given &= ~bit;
    if (isGiven) {
        given |= bit;
    }
}

ThingFields::ThingFields(const FieldValues& rest, const std::vector<CueSource>& sources, const Rules& rules) : now(rest) {
    for (const Field field : elementFields) {
        std::vector<StepTrain> trains = trainsOf(field, sources);
        if (!trains.empty()) {
            addTrack(field, std::move(trains), rules);
        }
    }
}

void ThingFields::addTrack(Field field, std::vector<StepTrain> trains, const Rules& rules) {
    switch (field) {
        case Field::Position:
        case Field::Rotation:
        case Field::Scale:
        case Field::Spacing:
            triples.push_back({field, {restOf(now, field, tripleOf(now, field)), std::move(trains), {.isInstant = rules.isCalm}}});
            return;
        case Field::Color:
            colors.push_back({field, {restOf(now, field, numbersOf(now.color)), std::move(trains), {}}});
            return;
        case Field::Brightness:
        case Field::Glow:
            lightNumbers.push_back({field, {restOf(now, field, std::array{numberOf(now, field)}), std::move(trains), {}}});
            return;
        default:
            break;
    }
    CueTrack<1>::Rules placeRules{.isInstant = rules.isCalm};
    if (field == Field::Degrees) {
        placeRules.sharingCopies = rules.copies;
    }
    placeNumbers.push_back({field, {restOf(now, field, std::array{numberOf(now, field)}), std::move(trains), placeRules}});
}

void ThingFields::take(const FieldTrack<1>& changed) {
    const auto& value = changed.track.value();
    now.setGiven(changed.field, value.has_value());
    // Only brightness and glow may have none. Without them, the light stays as strong as it is.
    numberOf(now, changed.field) = value.value_or(std::array{1.0f}).front();
}

void ThingFields::take(const FieldTrack<3>& changed) {
    const auto& value = changed.track.value();
    now.setGiven(changed.field, value.has_value());
    if (value) {
        tripleOf(now, changed.field) = *value;
    }
}

void ThingFields::take(const FieldTrack<colorWidth>& changed) {
    const auto& value = changed.track.value();
    now.setGiven(changed.field, value.has_value());
    if (value) {
        std::ranges::copy(*value, now.color.front().data());
    }
}

void ThingFields::updatePlace(double beat, const PathPool& paths) {
    const auto takeChanged = [this](const auto& changed) { take(changed); };
    const bool hasMoved = updateAll(triples, beat, paths, takeChanged);
    const bool hasRearranged = updateAll(placeNumbers, beat, paths, takeChanged);
    if (hasMoved || hasRearranged) {
        places++;
    }
}

void ThingFields::updateLight(double beat, const PathPool& paths) {
    const auto takeChanged = [this](const auto& changed) { take(changed); };
    const bool hasDimmed = updateAll(lightNumbers, beat, paths, takeChanged);
    const bool hasRecolored = updateAll(colors, beat, paths, takeChanged);
    if (hasDimmed || hasRecolored) {
        lights++;
    }
}

bool ThingFields::hasBrightnessCues() const {
    return std::ranges::any_of(lightNumbers, [](const auto& track) { return track.field == Field::Brightness; });
}

}
