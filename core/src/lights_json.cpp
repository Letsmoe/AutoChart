#include "autochart/lights_json.hpp"

#include "autochart/light_show.hpp"

#include <utility>

namespace autochart {
namespace {

using Json = nlohmann::ordered_json;

Json lampFilterJson(const LampFilter& lamps) {
    // Sections are given as their count and the index, every n-th lamp as the first lamp and n.
    int first = lamps.partCount;
    int second = lamps.part;
    if (lamps.kind == LampFilter::Kind::Every) {
        std::swap(first, second);
    }
    return Json{
        {"f", static_cast<int>(lamps.kind)}, {"p", first}, {"t", second}, {"r", 0}, {"c", 0}, {"n", 0}, {"s", 0}, {"l", 0}, {"d", 0}};
}

// The format counts a delay in total up to the last lamp's last step.
template <typename Box>
double delayBeats(const Box& box, double beatsPerSecond) {
    double seconds = box.delay.amount;
    if (box.delay.kind == Spread::Kind::Total && seconds > 0) {
        seconds += box.steps.back().seconds;
    }
    return seconds * beatsPerSecond;
}

Json colorBoxJson(const ColorBox& box, double beatsPerSecond) {
    Json steps = Json::array();
    for (const ColorStep& step : box.steps) {
        steps.push_back(Json{{"b", step.seconds * beatsPerSecond},
                             {"i", static_cast<int>(step.fades)},
                             {"c", static_cast<int>(step.color)},
                             {"s", step.brightness},
                             {"f", 0},
                             {"sb", 0},
                             {"sf", 0}});
    }
    return Json{{"f", lampFilterJson(box.lamps)},
                {"w", delayBeats(box, beatsPerSecond)},
                {"d", static_cast<int>(box.delay.kind)},
                {"r", 0},
                {"t", 1},
                {"b", 0},
                {"i", 0},
                {"e", steps}};
}

Json turnBoxJson(const TurnBox& box, double beatsPerSecond) {
    Json steps = Json::array();
    for (const TurnStep& step : box.steps) {
        steps.push_back(Json{{"b", step.seconds * beatsPerSecond},
                             {"p", 0},
                             {"e", static_cast<int>(step.easing)},
                             {"l", step.extraTurns},
                             {"r", step.degrees},
                             {"o", static_cast<int>(step.direction)}});
    }
    return Json{{"f", lampFilterJson(box.lamps)},
                {"w", delayBeats(box, beatsPerSecond)},
                {"d", static_cast<int>(box.delay.kind)},
                {"s", box.degrees.amount},
                {"t", static_cast<int>(box.degrees.kind)},
                {"b", 1},
                {"i", 0},
                {"a", static_cast<int>(box.axis)},
                {"r", 0},
                {"l", steps}};
}

Json moveBoxJson(const MoveBox& box, double beatsPerSecond) {
    Json steps = Json::array();
    for (const MoveStep& step : box.steps) {
        steps.push_back(Json{{"b", step.seconds * beatsPerSecond}, {"p", 0}, {"e", static_cast<int>(step.easing)}, {"t", step.distance}});
    }
    return Json{{"f", lampFilterJson(box.lamps)},
                {"w", delayBeats(box, beatsPerSecond)},
                {"d", static_cast<int>(box.delay.kind)},
                {"s", box.distance.amount},
                {"t", static_cast<int>(box.distance.kind)},
                {"b", 1},
                {"i", 0},
                {"a", static_cast<int>(box.axis)},
                {"r", 0},
                {"l", steps}};
}

template <typename Box>
Json groupEventsJson(const std::vector<GroupEvent<Box>>& events, double beatsPerFrame, double beatsPerSecond,
                     Json (*boxJson)(const Box&, double)) {
    Json result = Json::array();
    for (const GroupEvent<Box>& event : events) {
        Json boxes = Json::array();
        for (const Box& box : event.boxes) {
            boxes.push_back(boxJson(box, beatsPerSecond));
        }
        result.push_back(Json{{"b", event.frame * beatsPerFrame}, {"g", event.group}, {"e", boxes}});
    }
    return result;
}

}

Json lightsJson(const GroupLights& lights, double beatsPerSecond, int framesPerSecond) {
    const double beatsPerFrame = beatsPerSecond / framesPerSecond;
    Json events = Json::array();
    Json colorChanges = Json::array();
    for (const LightEvent& light : lights.events) {
        const double beat = light.frame * beatsPerFrame;
        if (light.type == PeakColors) {
            colorChanges.push_back(Json{{"b", beat}, {"o", light.value == 1}});
            continue;
        }
        events.push_back(Json{{"b", beat}, {"et", light.type}, {"i", light.value}, {"f", light.brightness}});
    }
    return Json{
        {"events", events},
        {"colorChanges", colorChanges},
        {"colors", groupEventsJson(lights.colors, beatsPerFrame, beatsPerSecond, colorBoxJson)},
        {"turns", groupEventsJson(lights.turns, beatsPerFrame, beatsPerSecond, turnBoxJson)},
        {"moves", groupEventsJson(lights.moves, beatsPerFrame, beatsPerSecond, moveBoxJson)},
    };
}

}
