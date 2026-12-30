// A recorded play of the site shown with the player's own. The rules of autochart_pc.h hold here too; places and times are
// those of autochart_play.h.
#pragma once

#include "autochart_play.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AutoChartReplay AutoChartReplay;
typedef struct AutoChartGhost AutoChartGhost;

typedef struct AutoChartGhostMoment {
    AutoChartPlayPose leftSaber;
    AutoChartPlayPose rightSaber;
    // False before the first frame, after the last one and in gaps of the recording.
    int32_t isShown;
    int32_t score;
} AutoChartGhostMoment;

// The recording that a finished job "replay" brought; null if it brought none. Independent of the job.
AUTOCHART_API AutoChartReplay* autochart_replay_take(AutoChartJob* job);
AUTOCHART_API void autochart_replay_release(AutoChartReplay* replay);

// Mirrors the recording for a player of the other hand, and only counts the notes that are due from startSeconds on.
// Independent of the replay.
AUTOCHART_API AutoChartGhost* autochart_ghost_open(AutoChartReplay* replay, int32_t isLeftHanded, double startSeconds);
// Does not allocate, so it may be asked in every frame.
AUTOCHART_API void autochart_ghost_at(AutoChartGhost* ghost, double seconds, AutoChartGhostMoment* moment);
// Metres to raise the ghost so that it cuts where this player's notes are, whose three rows are at these heights, the
// bottom one first.
AUTOCHART_API float autochart_ghost_height(AutoChartGhost* ghost, const float* rowHeights);
AUTOCHART_API void autochart_ghost_close(AutoChartGhost* ghost);

// Writes a text such as "+1234" as UTF-16, without a zero at the end, and returns how many characters it has. Does not
// allocate.
AUTOCHART_API int32_t autochart_difference_text(int32_t difference, uint16_t* text, int32_t capacity);

#ifdef __cplusplus
}
#endif
