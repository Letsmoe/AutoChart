// Keeps the recording of a finished play for the site's leaderboards. The rules of autochart_pc.h hold here too.
//
// Places are in metres: x to the right, y up, z away from the player. Times are song time in seconds.
#pragma once

#include "autochart_pc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AutoChartPlayPose {
    float position[3];
    // x, y, z and w of a quaternion.
    float rotation[4];
} AutoChartPlayPose;

// The site takes at most 60 a second.
typedef struct AutoChartPlayFrame {
    double seconds;
    AutoChartPlayPose head;
    AutoChartPlayPose leftSaber;
    AutoChartPlayPose rightSaber;
} AutoChartPlayFrame;

typedef enum AutoChartPlayEventKind {
    AUTOCHART_PLAY_CUT = 0,
    AUTOCHART_PLAY_BAD_CUT = 1,
    AUTOCHART_PLAY_MISS = 2,
    AUTOCHART_PLAY_BOMB = 3,
    AUTOCHART_PLAY_WALL = 4,
} AutoChartPlayEventKind;

typedef struct AutoChartPlayEvent {
    int32_t kind;
    // Of a chain, behind its head.
    int32_t isLink;
    // 0 left, 1 right.
    int32_t color;
    int32_t column;
    int32_t row;
    // When the note was due and when it was hit.
    float noteSeconds;
    float seconds;
    float saberSpeed;
    float cutPoint[3];
    float cutDistance;
    // Shares of a full swing, 0 to 1.
    float beforeRating;
    float afterRating;
} AutoChartPlayEvent;

// Starts a job that writes the play into its folder, where the job accountPlays finds it. The request is
// {"levelFolderName", "versions", "playFolder", "difficulty", "score", "isLeftHanded", "gameVersion"}.
// The answer is {"isKept"}: plays of levels that did not come from the site are not. Null if the job could not start.
// The frames and events are copied before this returns.
AUTOCHART_API AutoChartJob* autochart_play_keep(const char* request, const AutoChartPlayFrame* frames, int64_t frameCount,
                                                const AutoChartPlayEvent* events, int64_t eventCount, char** error);

#ifdef __cplusplus
}
#endif
