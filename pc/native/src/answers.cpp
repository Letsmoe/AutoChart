#include "answers.hpp"

#include "autochart/community_levels.hpp"
#include "autochart/errors.hpp"
#include "autochart/playlists.hpp"
#include "autochart/workout.hpp"
#include "level_choices.hpp"

#include <algorithm>
#include <array>
#include <map>

namespace autochart::pc {
namespace {

using Json = nlohmann::json;
using Answer = Json (*)(const Json&);

std::optional<double> starsIn(const Json& content) {
    if (!content.contains("stars")) {
        return std::nullopt;
    }
    return content.at("stars").get<double>();
}

WorkoutLevel workoutLevelIn(const Json& content) {
    WorkoutLevel level{.song = content.at("song").get<std::string>(), .seconds = content.at("seconds").get<double>()};
    for (const Json& chart : content.at("charts")) {
        level.charts.push_back({.difficulty = difficultyNamed(chart.at("difficulty").get<std::string>()),
                                .notesPerSecond = chart.at("notes").get<double>() / std::max(1.0, level.seconds),
                                .stars = starsIn(chart)});
    }
    return level;
}

Toughness toughnessNamed(const std::string& name) {
    constexpr std::array<std::pair<const char*, Toughness>, 3> names{
        {{"Relaxed", Toughness::Relaxed}, {"Steady", Toughness::Steady}, {"Tough", Toughness::Tough}}};
    const auto found = std::ranges::find_if(names, [&](const auto& entry) { return entry.first == name; });
    if (found == names.end()) {
        throw UserError("A workout cannot be " + name + ".");
    }
    return found->second;
}

Json planWorkoutFor(const Json& request) {
    std::vector<WorkoutLevel> levels;
    std::ranges::transform(request.at("levels"), std::back_inserter(levels), workoutLevelIn);
    const Difficulty usual = difficultyNamed(request.at("usualDifficulty").get<std::string>());
    const WorkoutWish wish{.minutes = std::clamp(request.at("minutes").get<int>(), fewestWorkoutMinutes, mostWorkoutMinutes),
                           .toughness = toughnessNamed(request.at("toughness").get<std::string>()),
                           .player = {.notesPerSecond = usualNotesPerSecond(usual), .stars = starsIn(request)},
                           .seed = request.at("seed").get<unsigned>()};
    const WorkoutPlan plan = planWorkout(levels, wish);
    Json steps = Json::array();
    for (const PlannedLevel& step : plan.levels) {
        steps.push_back({{"level", step.level}, {"chart", step.chart}, {"phase", phaseName(step.phase)}});
    }
    return {{"steps", steps}, {"text", planText(plan, wish)}, {"minutes", wish.minutes}};
}

Json verdictOnDare(const Json& request) {
    std::optional<RaceOpponent> dare;
    if (request.contains("scoreToBeat")) {
        dare = RaceOpponent{.playerName = request.at("name").get<std::string>(), .scoreToBeat = request.at("scoreToBeat").get<int>()};
    }
    const auto verdict =
        dareVerdict(dare, request.at("isRunChanged").get<bool>(), request.at("isCleared").get<bool>(), request.at("score").get<int>());
    return {{"text", verdict.value_or("")}};
}

Json textOfDownloaded(const Json& request) {
    return {{"text", downloadedText(request.at("downloaded").get<std::size_t>(), request.at("total").get<std::size_t>())}};
}

}

Json answerTo(const std::string& kind, const Json& request) {
    static const std::map<std::string, Answer> answers{
        {"planWorkout", planWorkoutFor}, {"dareVerdict", verdictOnDare}, {"downloadedText", textOfDownloaded}};
    const auto found = answers.find(kind);
    if (found == answers.end()) {
        throw UserError("There is no question called " + kind + ".");
    }
    return found->second(request);
}

}
