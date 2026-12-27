#include "decoration/tempo_map.hpp"

#include "autochart/errors.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <functional>

namespace autochart {
namespace {

using Json = nlohmann::json;

constexpr double usualTempo = 120;
constexpr int tempoEventType = 100;

double usable(double beatsPerMinute, double fallback) {
    if (beatsPerMinute > 0 && beatsPerMinute < 100'000) {
        return beatsPerMinute;
    }
    return fallback;
}

double numberOr(const Json& object, const char* name, double fallback) {
    const auto found = object.find(name);
    if (found == object.end() || !found->is_number()) {
        return fallback;
    }
    return found->get<double>();
}

const Json& listOf(const Json& object, const char* name) {
    static const Json none = Json::array();
    const auto found = object.find(name);
    if (found == object.end() || !found->is_array()) {
        return none;
    }
    return *found;
}

template <typename Result>
Result reading(const std::function<Result()>& work) {
    try {
        return work();
    } catch (const Json::exception&) {
        throw UserError("The tempo of this level cannot be read");
    }
}

std::string fileNameOf(const Json& difficulty) {
    const std::string name = difficulty.value("_beatmapFilename", "");
    if (name.find_first_of("/\\") != std::string::npos) {
        return {};
    }
    return name;
}

std::string fileInSet(const Json& set, std::string_view difficulty) {
    for (const Json& entry : listOf(set, "_difficultyBeatmaps")) {
        if (entry.value("_difficulty", "") == difficulty) {
            return fileNameOf(entry);
        }
    }
    return {};
}

std::string wantedFile(const Json& info, std::string_view characteristic, std::string_view difficulty) {
    for (const Json& set : listOf(info, "_difficultyBeatmapSets")) {
        if (set.value("_beatmapCharacteristicName", "") != characteristic) {
            continue;
        }
        const std::string file = fileInSet(set, difficulty);
        if (!file.empty()) {
            return file;
        }
    }
    return {};
}

std::vector<TempoChange> tempoChangesIn(const Json& difficulty) {
    std::vector<TempoChange> changes;
    for (const Json& change : listOf(difficulty, "bpmEvents")) {
        changes.push_back({.beat = numberOr(change, "b", 0), .beatsPerMinute = numberOr(change, "m", usualTempo)});
    }
    for (const Json& event : listOf(difficulty, "_events")) {
        if (numberOr(event, "_type", 0) == tempoEventType) {
            changes.push_back({.beat = numberOr(event, "_time", 0), .beatsPerMinute = numberOr(event, "_floatValue", 1)});
        }
    }
    return changes;
}

}

TempoMap::TempoMap(double beatsPerMinute, std::vector<TempoChange> changes) {
    segments.push_back({.beat = 0, .seconds = 0, .beatsPerMinute = usable(beatsPerMinute, usualTempo)});
    std::ranges::stable_sort(changes, {}, &TempoChange::beat);
    for (const TempoChange& change : changes) {
        const Segment& latest = segments.back();
        const double beat = std::max(0.0, change.beat);
        segments.push_back({
            .beat = beat,
            .seconds = latest.seconds + (beat - latest.beat) * 60 / latest.beatsPerMinute,
            .beatsPerMinute = usable(change.beatsPerMinute, latest.beatsPerMinute),
        });
    }
}

double TempoMap::beat(double seconds) const {
    const auto next = std::ranges::upper_bound(segments.begin() + 1, segments.end(), seconds, {}, &Segment::seconds);
    const Segment& segment = *(next - 1);
    return segment.beat + (seconds - segment.seconds) * segment.beatsPerMinute / 60;
}

double TempoMap::beatsPerMinuteAt(double beat) const {
    const auto next = std::ranges::upper_bound(segments.begin() + 1, segments.end(), beat, {}, &Segment::beat);
    return (next - 1)->beatsPerMinute;
}

std::string difficultyFile(std::string_view infoFile, std::string_view characteristic, std::string_view difficulty) {
    return reading<std::string>([&] { return wantedFile(Json::parse(infoFile), characteristic, difficulty); });
}

std::vector<TempoChange> readTempoChanges(std::string_view file) {
    return reading<std::vector<TempoChange>>([&] { return tempoChangesIn(Json::parse(file)); });
}

}
