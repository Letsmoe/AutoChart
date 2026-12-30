#pragma once

#include "autochart/chart.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

// Plans which levels make up a workout.
namespace autochart {

struct WorkoutChart {
    Difficulty difficulty = Difficulty::Easy;
    double notesPerSecond = 0;
    // As the site rates it; empty if not known.
    std::optional<double> stars;
};

struct WorkoutLevel {
    // The same for all levels of one song, of which a workout takes only one.
    std::string song;
    double seconds = 0;
    std::vector<WorkoutChart> charts;
};

// What the player manages well.
struct PlayerLevel {
    double notesPerSecond = 0;
    // Counts instead of the notes per second, if some levels have stars too.
    std::optional<double> stars;
};

enum class Toughness { Relaxed, Steady, Tough };

struct WorkoutWish {
    int minutes = 30;
    Toughness toughness = Toughness::Steady;
    PlayerLevel player;
    // Another one gives another mix.
    unsigned seed = 0;
};

enum class WorkoutPhase { WarmUp, Push, Recovery, CoolDown };

struct PlannedLevel {
    // Among the levels, and among that level's charts.
    std::size_t level = 0;
    std::size_t chart = 0;
    WorkoutPhase phase = WorkoutPhase::WarmUp;
    // In notes per second, made comparable with the player's level.
    double effort = 0;
};

struct WorkoutPlan {
    // Empty if the levels do not make up the wished time.
    std::vector<PlannedLevel> levels;
    // Of the planned levels and the breaks before them.
    double seconds = 0;
    // The longest workout found, for an empty plan.
    double longestSeconds = 0;
};

inline constexpr int fewestWorkoutMinutes = 10;
inline constexpr int mostWorkoutMinutes = 60;
// Before each level.
inline constexpr double workoutBreakSeconds = 15;
// How far the plan may be from the wished time.
inline constexpr double workoutLeewaySeconds = 90;

// The notes per second that somebody manages who usually plays this difficulty.
double usualNotesPerSecond(Difficulty difficulty);

WorkoutPlan planWorkout(const std::vector<WorkoutLevel>& levels, const WorkoutWish& wish);

std::string phaseName(WorkoutPhase phase);
// Such as "9 levels, 31 min", or why there is no plan.
std::string planText(const WorkoutPlan& plan, const WorkoutWish& wish);

}
