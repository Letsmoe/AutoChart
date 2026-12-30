#include "autochart/workout.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string_view>

namespace autochart {
namespace {

// Shares of the wished time.
constexpr double warmUpShare = 0.2;
constexpr double coolDownStart = 0.85;
// Of each cycle of pushing and recovering, the share that pushes.
constexpr double pushShare = 0.65;
constexpr double minutesPerCycle = 8;

// Relative to the hardest stretches.
constexpr double recoveryEffort = 0.72;
constexpr double mostEffort = 1.25;
constexpr double largestStepShare = 0.35;
constexpr double smallestStep = 0.8;

// The search keeps the best partial plans of each stretch of time. No level is this short, so every step leads into a
// later stretch.
constexpr double bucketSeconds = 15;
constexpr double shortestLevelSeconds = 30;
constexpr std::size_t keptPerBucket = 6;
// How much chance counts against fitting the effort.
constexpr double chanceWeight = 0.02;

struct Node {
    const Node* parent = nullptr;
    PlannedLevel planned;
    double seconds = 0;
    double cost = 0;
};

using Buckets = std::vector<std::vector<Node>>;

struct Search {
    const std::vector<WorkoutLevel>& levels;
    const WorkoutWish& wish;
    double starRatio = 0;
    double peak = 0;
    double wishedSeconds = 0;
    // By level: the same number for the same song, which is faster to compare than its name.
    std::vector<std::size_t> songs;
};

std::vector<std::size_t> songNumbers(const std::vector<WorkoutLevel>& levels) {
    std::map<std::string_view, std::size_t> known;
    std::vector<std::size_t> numbers;
    for (const WorkoutLevel& level : levels) {
        numbers.push_back(known.try_emplace(level.song, known.size()).first->second);
    }
    return numbers;
}

void addStarRatios(const WorkoutLevel& level, std::vector<double>& ratios) {
    for (const WorkoutChart& chart : level.charts) {
        if (chart.stars && *chart.stars > 0) {
            ratios.push_back(chart.notesPerSecond / *chart.stars);
        }
    }
}

// How many notes per second one star stands for; 0 if too few levels have stars to tell.
double notesPerStar(const std::vector<WorkoutLevel>& levels) {
    std::vector<double> ratios;
    for (const WorkoutLevel& level : levels) {
        addStarRatios(level, ratios);
    }
    constexpr std::size_t fewestRatios = 3;
    if (ratios.size() < fewestRatios) {
        return 0;
    }
    const auto middle = ratios.begin() + static_cast<std::ptrdiff_t>(ratios.size() / 2);
    std::ranges::nth_element(ratios, middle);
    return *middle;
}

double effortOf(const WorkoutChart& chart, double starRatio) {
    if (!chart.stars || starRatio <= 0) {
        return chart.notesPerSecond;
    }
    return (chart.notesPerSecond + *chart.stars * starRatio) / 2;
}

double toughnessFactor(Toughness toughness) {
    switch (toughness) {
        case Toughness::Relaxed:
            return 0.8;
        case Toughness::Steady:
            return 1;
        case Toughness::Tough:
            return 1.2;
    }
    return 1;
}

double peakEffort(const WorkoutWish& wish, double starRatio) {
    double usual = wish.player.notesPerSecond;
    if (wish.player.stars && starRatio > 0) {
        usual = *wish.player.stars * starRatio;
    }
    return usual * toughnessFactor(wish.toughness);
}

// Where in the workout a moment lies, as a share of the wished time.
WorkoutPhase phaseAt(double share, int minutes) {
    if (share < warmUpShare) {
        return WorkoutPhase::WarmUp;
    }
    if (share >= coolDownStart) {
        return WorkoutPhase::CoolDown;
    }
    const double middle = coolDownStart - warmUpShare;
    const double cycles = std::max(1.0, std::round(middle * minutes / minutesPerCycle));
    double whole = 0;
    if (std::modf((share - warmUpShare) / middle * cycles, &whole) < pushShare) {
        return WorkoutPhase::Push;
    }
    return WorkoutPhase::Recovery;
}

// Relative to the hardest stretches. The warm-up rises and the cool-down falls.
double wantedEffort(WorkoutPhase phase, double share) {
    switch (phase) {
        case WorkoutPhase::WarmUp:
            return 0.55 + 0.3 * share / warmUpShare;
        case WorkoutPhase::Push:
            return 1;
        case WorkoutPhase::Recovery:
            return recoveryEffort;
        case WorkoutPhase::CoolDown:
            return 0.75 - 0.2 * std::min(1.0, (share - coolDownStart) / (1 - coolDownStart));
    }
    return 1;
}

// From 0 to 1, the same for the same level and seed.
double chance(std::size_t level, unsigned seed) {
    std::uint32_t mixed = static_cast<std::uint32_t>(level + 1) * 2654435761U + seed * 40503U;
    mixed ^= mixed >> 15;
    mixed *= 2246822519U;
    mixed ^= mixed >> 13;
    return static_cast<double>(mixed % 1000) / 1000;
}

bool isUsed(const Search& search, const Node& node, std::size_t level) {
    for (const Node* step = &node; step->parent; step = step->parent) {
        if (search.songs[step->planned.level] == search.songs[level]) {
            return true;
        }
    }
    return false;
}

bool isAllowed(const Search& search, const Node& node, double effort) {
    if (effort > search.peak * mostEffort) {
        return false;
    }
    const double largestStep = std::max(smallestStep, search.peak * largestStepShare);
    return !node.parent || std::abs(effort - node.planned.effort) <= largestStep;
}

double costPerSecond(const Node& node) {
    return node.cost / node.seconds;
}

void offer(std::vector<Node>& bucket, const Node& node) {
    if (bucket.size() < keptPerBucket) {
        bucket.push_back(node);
        return;
    }
    const auto worst = std::ranges::max_element(bucket, {}, costPerSecond);
    if (costPerSecond(node) < costPerSecond(*worst)) {
        *worst = node;
    }
}

void extendWith(const Search& search, const Node& node, std::size_t level, std::size_t chart, Buckets& buckets) {
    const WorkoutLevel& added = search.levels[level];
    const double seconds = node.seconds + workoutBreakSeconds + added.seconds;
    const double effort = effortOf(added.charts[chart], search.starRatio);
    if (seconds > search.wishedSeconds + workoutLeewaySeconds || !isAllowed(search, node, effort)) {
        return;
    }
    const double share = (node.seconds + workoutBreakSeconds + added.seconds / 2) / search.wishedSeconds;
    const WorkoutPhase phase = phaseAt(share, search.wish.minutes);
    const double miss = effort / search.peak - wantedEffort(phase, share);
    const double cost = node.cost + added.seconds * (miss * miss + chanceWeight * chance(level, search.wish.seed));
    offer(buckets[static_cast<std::size_t>(seconds / bucketSeconds)], {&node, {level, chart, phase, effort}, seconds, cost});
}

void extend(const Search& search, const Node& node, Buckets& buckets) {
    for (std::size_t level = 0; level < search.levels.size(); level++) {
        const WorkoutLevel& candidate = search.levels[level];
        if (candidate.seconds < shortestLevelSeconds || isUsed(search, node, level)) {
            continue;
        }
        for (std::size_t chart = 0; chart < candidate.charts.size(); chart++) {
            extendWith(search, node, level, chart, buckets);
        }
    }
}

// Lower is better: how well the efforts fit, and a little how close the time comes.
double planScore(const Search& search, const Node& node) {
    constexpr double timeWeight = 0.002;
    return costPerSecond(node) + timeWeight * std::abs(node.seconds - search.wishedSeconds) / workoutLeewaySeconds;
}

WorkoutPlan planOf(const Node& last) {
    WorkoutPlan plan{.levels = {}, .seconds = last.seconds, .longestSeconds = last.seconds};
    for (const Node* step = &last; step->parent; step = step->parent) {
        plan.levels.push_back(step->planned);
    }
    std::ranges::reverse(plan.levels);
    return plan;
}

// Takes the node if it comes close enough to the wished time and fits better than the best one so far.
void consider(const Search& search, const Node& node, const Node*& best) {
    const bool fits = node.parent && std::abs(node.seconds - search.wishedSeconds) <= workoutLeewaySeconds;
    if (fits && (!best || planScore(search, node) < planScore(search, *best))) {
        best = &node;
    }
}

WorkoutPlan bestPlan(const Search& search, const Buckets& buckets) {
    const Node* best = nullptr;
    double longestSeconds = 0;
    for (const std::vector<Node>& bucket : buckets) {
        for (const Node& node : bucket) {
            longestSeconds = std::max(longestSeconds, node.seconds);
            consider(search, node, best);
        }
    }
    if (!best) {
        return {.levels = {}, .seconds = 0, .longestSeconds = longestSeconds};
    }
    return planOf(*best);
}

std::string minutesText(double seconds) {
    return std::to_string(std::lround(seconds / 60)) + " min";
}

}

// About what the model writes at each difficulty.
double usualNotesPerSecond(Difficulty difficulty) {
    switch (difficulty) {
        case Difficulty::Easy:
            return 1.7;
        case Difficulty::Normal:
            return 2.4;
        case Difficulty::Hard:
            return 3.3;
        case Difficulty::Expert:
            return 4.3;
        case Difficulty::ExpertPlus:
            return 5.4;
    }
    return 2.4;
}

WorkoutPlan planWorkout(const std::vector<WorkoutLevel>& levels, const WorkoutWish& wish) {
    Search search{.levels = levels, .wish = wish};
    search.songs = songNumbers(levels);
    search.starRatio = notesPerStar(levels);
    search.peak = peakEffort(wish, search.starRatio);
    search.wishedSeconds = std::clamp(wish.minutes, fewestWorkoutMinutes, mostWorkoutMinutes) * 60.0;
    if (search.peak <= 0) {
        return {};
    }
    const std::size_t bucketCount = static_cast<std::size_t>((search.wishedSeconds + workoutLeewaySeconds) / bucketSeconds) + 1;
    Buckets buckets(bucketCount);
    for (std::vector<Node>& bucket : buckets) {
        // Plans point at the ones they extend, which must not move.
        bucket.reserve(keptPerBucket);
    }
    buckets.front().push_back({});
    for (const std::vector<Node>& bucket : buckets) {
        for (const Node& node : bucket) {
            extend(search, node, buckets);
        }
    }
    return bestPlan(search, buckets);
}

std::string phaseName(WorkoutPhase phase) {
    switch (phase) {
        case WorkoutPhase::WarmUp:
            return "Warm-up";
        case WorkoutPhase::Push:
            return "Push";
        case WorkoutPhase::Recovery:
            return "Recovery";
        case WorkoutPhase::CoolDown:
            return "Cool-down";
    }
    return "";
}

std::string planText(const WorkoutPlan& plan, const WorkoutWish& wish) {
    if (plan.levels.size() == 1) {
        return "1 level, " + minutesText(plan.seconds);
    }
    if (!plan.levels.empty()) {
        return std::to_string(plan.levels.size()) + " levels, " + minutesText(plan.seconds);
    }
    if (plan.longestSeconds <= 0) {
        return "None of your levels fits. Try another level or get more levels";
    }
    if (plan.longestSeconds < wish.minutes * 60 - workoutLeewaySeconds) {
        return "Too few levels: enough for about " + minutesText(plan.longestSeconds) + " only";
    }
    return "Your levels don't add up to this time. Try another one";
}

}
