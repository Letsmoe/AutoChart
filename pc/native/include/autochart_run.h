// Levels that follow one another: what a workout is made of, what happens between its levels, and which levels of the
// playlists are downloaded next. The rules of autochart_pc.h hold here too, but a run and the downloads may only be used
// from one thread at a time.
#pragma once

#include "autochart_pc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Answers a question that needs neither files nor the site, or null with an error.
//
// planWorkout     {"levels": [{"song", "seconds", "charts": [{"difficulty", "notes", "stars"}]}], "minutes", "toughness",
//                 "usualDifficulty", "stars", "seed"} -> {"steps": [{"level", "chart", "phase"}], "text", "minutes"}
//                 The stars may be missing. Levels of the same song name the same "song". The toughness is Relaxed, Steady
//                 or Tough. The steps are empty if the levels do not make up the time; the text says so. The answer's
//                 minutes lie within what is possible.
// dareVerdict     {"name", "scoreToBeat", "isRunChanged", "isCleared", "score"} -> {"text"}
//                 Without a score to beat, or if the run decides nothing, the text is empty.
// downloadedText  {"downloaded", "total"} -> {"text"}
AUTOCHART_API char* autochart_ask(const char* kind, const char* request, char** error);

typedef struct AutoChartRun AutoChartRun;
typedef struct AutoChartDownloads AutoChartDownloads;

typedef enum AutoChartRunState {
    AUTOCHART_RUN_IDLE = 0,
    // The break before a level.
    AUTOCHART_RUN_COUNTDOWN = 1,
    AUTOCHART_RUN_PAUSED = 2,
    // The level is downloaded or loaded.
    AUTOCHART_RUN_PREPARING = 3,
    AUTOCHART_RUN_PLAYING = 4,
    AUTOCHART_RUN_FINISHED = 5,
} AutoChartRunState;

typedef struct AutoChartRunStanding {
    double preparingSeconds;
    int32_t state;
    // Of the next or running level; the number of levels after the last one.
    int32_t position;
    int32_t secondsLeft;
    // Another one whenever a preparation is given up, so that a late start can be told apart.
    int32_t attempt;
} AutoChartRunStanding;

AUTOCHART_API AutoChartRun* autochart_run_open(void);
// Counts the break down. The standing is the one afterwards.
AUTOCHART_API void autochart_run_tick(AutoChartRun* run, double elapsedSeconds, AutoChartRunStanding* standing);
// Commands are {"command": "start", "titles": [...]}, {"command": "unavailable", "reason"},
// {"command": "ended", "end": "Cleared", "Failed" or "Quit", "seconds", "notesHit", "longestCombo"}, and "show", "started",
// "lost", "skip", "pause", "resume", "stop" and "close".
// The answer is {"notice", "summary", "bestMoment"} after the command, or null with an error.
AUTOCHART_API char* autochart_run_send(AutoChartRun* run, const char* command, char** error);
AUTOCHART_API void autochart_run_close(AutoChartRun* run);

// The request is {"levelsFolder", "versions"}, as for the job communityInstall.
AUTOCHART_API AutoChartDownloads* autochart_downloads_open(const char* request, char** error);
// Commands are {"command": "set", "playlists": those of the job playlists}, {"command": "request", "playlist": its id},
// {"command": "stop", "playlist"}, {"command": "next"} and {"command": "show"}. All of them may say "isAutomatic": then
// missing levels come by themselves, once. The answer is {"waiting": [folder names], "next": a level}; only "next" takes
// one, and it is missing if none waits.
AUTOCHART_API char* autochart_downloads_send(AutoChartDownloads* downloads, const char* command, char** error);
AUTOCHART_API void autochart_downloads_close(AutoChartDownloads* downloads);

#ifdef __cplusplus
}
#endif
