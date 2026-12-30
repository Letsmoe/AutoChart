#include "autochart_accessible.h"

#include "autochart/accessibility.hpp"
#include "autochart/errors.hpp"
#include "c_helpers.hpp"
#include "level_choices.hpp"

#include <span>

using autochart::AccessibleOptions;
using autochart::AdaptedLevel;
using autochart::AdaptedNote;
using autochart::AdaptedSlider;
using autochart::Hand;
using autochart::LevelObjects;
using autochart::Note;
using autochart::pc::guarded;
using autochart::pc::Json;
using autochart::pc::required;

namespace {

Hand handOf(const AutoChartLevelObject& object) {
    if (object.hand == 0) {
        return Hand::Left;
    }
    return Hand::Right;
}

int32_t numberOf(Hand hand) {
    return static_cast<int32_t>(hand == Hand::Right);
}

Note headOf(const AutoChartLevelObject& object) {
    return {.column = object.column, .row = object.row, .direction = object.direction};
}

void addSlider(LevelObjects& level, const AutoChartLevelObject& object) {
    level.sliders.push_back({.isChain = object.kind == AUTOCHART_OBJECT_CHAIN,
                             .hand = handOf(object),
                             .headSeconds = object.seconds,
                             .tailSeconds = object.endSeconds,
                             .head = headOf(object),
                             .tail = {.column = object.tailColumn, .row = object.tailRow, .direction = object.tailDirection}});
}

void add(LevelObjects& level, const AutoChartLevelObject& object) {
    switch (object.kind) {
        case AUTOCHART_OBJECT_NOTE:
            level.notes.push_back({.seconds = object.seconds, .beat = object.beat, .hand = handOf(object), .note = headOf(object)});
            return;
        case AUTOCHART_OBJECT_ARC:
        case AUTOCHART_OBJECT_CHAIN:
            addSlider(level, object);
            return;
        case AUTOCHART_OBJECT_BOMB:
            level.bombs.push_back({.seconds = object.seconds, .column = object.column, .row = object.row});
            return;
        case AUTOCHART_OBJECT_WALL:
            level.walls.push_back({.seconds = object.seconds,
                                   .duration = object.endSeconds - object.seconds,
                                   .column = object.column,
                                   .row = object.row,
                                   .width = object.width,
                                   .height = object.height});
            return;
        default:
            throw autochart::UserError("The level holds something unknown.");
    }
}

AutoChartAdaptedObject contentOf(const std::optional<AdaptedNote>& note) {
    if (!note) {
        return {};
    }
    return {.secondsSinceLast = note->secondsSinceLast,
            .secondsToNext = note->secondsToNext,
            .isKept = 1,
            .isChanged = 1,
            .hand = numberOf(note->hand),
            .column = note->note.column,
            .row = note->note.row,
            .direction = note->note.direction,
            .jumpLayer = note->jumpLayer,
            .isArcHead = note->isArcHead,
            .isArcTail = note->isArcTail,
            .isChainHead = note->isChainHead};
}

AutoChartAdaptedObject contentOf(const std::optional<AdaptedSlider>& slider) {
    if (!slider) {
        return {};
    }
    return {.isKept = 1,
            .isChanged = 1,
            .hand = numberOf(slider->hand),
            .column = slider->head.column,
            .row = slider->head.row,
            .direction = slider->head.direction,
            .tailColumn = slider->tail.column,
            .tailRow = slider->tail.row,
            .tailDirection = slider->tail.direction};
}

// Hands out the answers of each kind in the order of the level's objects.
class Answers {
public:
    explicit Answers(const AdaptedLevel& level) : level(level) {}

    AutoChartAdaptedObject next(int32_t kind) {
        switch (kind) {
            case AUTOCHART_OBJECT_NOTE:
                return contentOf(level.notes.at(note++));
            case AUTOCHART_OBJECT_BOMB:
                return {.isKept = level.bombs.at(bomb++)};
            case AUTOCHART_OBJECT_WALL:
                return {.isKept = level.walls.at(wall++)};
            default:
                return contentOf(level.sliders.at(slider++));
        }
    }

private:
    const AdaptedLevel& level;
    std::size_t note = 0;
    std::size_t slider = 0;
    std::size_t bomb = 0;
    std::size_t wall = 0;
};

// Walls can change on their own; then the notes and what belongs to them are left as they are.
AutoChartAdaptedObject answerFor(const AutoChartLevelObject& object, Answers& answers, const AccessibleOptions& options) {
    const AutoChartAdaptedObject answer = answers.next(object.kind);
    if (object.kind == AUTOCHART_OBJECT_WALL || options.changesNotes()) {
        return answer;
    }
    return {.isKept = 1};
}

void adapt(const Json& request, std::span<const AutoChartLevelObject> objects, AutoChartAdaptedObject* adapted) {
    const AccessibleOptions options = autochart::optionsNamed(request.at("options").get<std::string>());
    LevelObjects level;
    for (const AutoChartLevelObject& object : objects) {
        add(level, object);
    }
    const AdaptedLevel changed = adaptLevel(level, options, autochart::pc::difficultyNamed(request.at("difficulty").get<std::string>()));
    Answers answers(changed);
    for (std::size_t index = 0; index < objects.size(); index++) {
        adapted[index] = answerFor(objects[index], answers, options);
    }
}

}

int32_t autochart_level_adapt(const char* request, const AutoChartLevelObject* objects, int64_t count, AutoChartAdaptedObject* adapted,
                              char** error) {
    return guarded<int32_t>(error, 0, [&] {
        if (count < 0 || (count > 0 && (objects == nullptr || adapted == nullptr))) {
            throw autochart::UserError("The level is damaged.");
        }
        adapt(Json::parse(required(request)), std::span(objects, static_cast<std::size_t>(count)), adapted);
        return 1;
    });
}
