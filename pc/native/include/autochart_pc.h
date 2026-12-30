// The generator as a Windows library, for any language that can call C.
//
// - All text is UTF-8 and ends with a zero. Requests and answers are JSON, described where they are used.
// - Text the library returns belongs to the caller, who gives it back with autochart_text_free.
// - No function throws or waits for long. What takes time is a job with a thread of its own and lowered priority.
// - A job may be used from any thread. A queue may only be used from one thread at a time.
#pragma once

#include <stdint.h>

#ifdef AUTOCHART_PC_BUILD
#define AUTOCHART_API __declspec(dllexport)
#else
#define AUTOCHART_API __declspec(dllimport)
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Goes up with every change that callers have to know about.
#define AUTOCHART_INTERFACE_VERSION 4

typedef struct AutoChartJob AutoChartJob;
typedef struct AutoChartQueue AutoChartQueue;

typedef enum AutoChartJobState {
    AUTOCHART_JOB_RUNNING = 0,
    AUTOCHART_JOB_SUCCEEDED = 1,
    AUTOCHART_JOB_CANCELLED = 2,
    AUTOCHART_JOB_FAILED = 3,
} AutoChartJobState;

AUTOCHART_API int32_t autochart_interface_version(void);
// {"version", "difficulties", "densities", "stages", "extras", "site", "siteFolderPrefix"}: the names that requests may use,
// how many moments with notes per second each difficulty usually has, and the site that the library was built for, as players read it. The
// prefix comes before the folder names of its levels; it is empty for the public site.
AUTOCHART_API char* autochart_describe(void);
AUTOCHART_API void autochart_text_free(char* text);

// The kinds of jobs, with their requests and answers. Paths are absolute, or relative to the working directory.
//
// Level settings are {"difficulty", "density": 2.5, "without": "bombs walls", "stage": "Big Mirror"}; all but the difficulty
// may be missing.
//
// generate   {"song", "levelFolder", "modelFolder", "temporaryFolder", "defaultCover", level settings, "seed", "threads"}
//            -> {"folder", "notes", "stage", "seconds", "modelVersion"}
//            The last two of the request may be missing. Only one job at a time may use a temporary folder.
// findSongs  {"folders": [...]} -> {"songs": [...]}
// covers     {"songs": [{"song", "cover"}]} -> {"found": [true, ...]}
//            Writes the cover of each song into its cover file, unless that is up to date.
// preview    {"song", "seconds"} -> {"sampleRate", "channels"}, and the sound as samples
// takeSong   {"levelFolder", "songFolder"} -> {"song"}
//            Copies the song of a level and its cover out of the level.
//
// Levels of the site. Every request to the site may name another one as "site", for tests. A request whose answer holds
// levels may name the "levelsFolder" and "versions" of communityInstall; then those that are there already are remembered.
//
// communitySearch   {"query", "page"} -> {"levels": [{"id", "version", "title", "artist", "mapper", "mapperText", "licenceText",
//                   "isAiGenerated", "seconds", "folderName", "difficulties": [{"name", "notes", "notesPerSecond"}], "coverUrl",
//                   "archiveUrl", "archiveSha256"}], "hasMore"}
//                   The newest first. The licence has to be shown where it is not empty.
// communityCovers   {"covers": [{"url", "cover"}]} -> {"loaded": [true, ...]}
// communityInstall  {"level", "levelsFolder", "temporaryFolder", "versions"} -> {"folder"}
//                   The level is one of a search. The file "versions" remembers what each folder holds.
// leaderboard       {"level": its id, "difficulty", "token"} -> {"stars", "places": [{"place", "player", "score"}], "own"}
//                   With a token of an account the answer may hold the player's own place. With "isAmongFriends" it only
//                   holds the player and their friends.
//
// The player's account on the site. Its token opens it and must not be logged. Where an answer has "isUnlinked", the site
// no longer knows the token, and the rest may be missing.
//
// accountStartLink    {} -> {"code", "secret", "secondsBetweenQuestions"}
//                     The player enters the code on the site. Nobody else may see the secret.
// accountWaitForLink  {"secret", "secondsBetweenQuestions"} -> {"token", "name"}
// accountEndLink      {"token"} -> {}
// accountSync         {"token", "isDownloading", "isUploading", "songFolders", "dataFolder", "levelsFolder", "importJournal"}
//                     -> {"isUnlinked", "text", "songsDownloaded", "levelsDownloaded"}
//                     Songs arrive in the first folder. The data folder holds the journals.
// accountPlays        {"token", "playFolder"} -> {"isUnlinked", "takesPart", "isExcluded", "sent", "refused", "waiting"}
//                     Sends the plays that autochart_play_keep wrote, or deletes them if the player does not take part.
//
// Playlists and workouts. See autochart_run.h for what is made of them. The token of the last job may be empty.
//
// playlists    {"token"} -> {"isUnlinked", "playlists": [{"id", "title", "description", "owner", "levels", "countText"}]}
// workoutLook  {"token", "levels": [their folders]} -> {"isUnlinked", "charts": [[{"difficulty", "notes"}, ...], ...], "stars",
//              "suggestions": [{"level", "difficulty", "stars"}]}
//              The difficulties of each folder that can be started, in the same order. The stars are what the player manages,
//              if the site knows that and may tell it.
//
// Newer versions of the mod. Only signed ones are read and installed.
//
// updateLook     {"gameVersion"} -> {"update": {"version", "notes", "needsOtherMods", "file", "sha256", "bytes"}}
//                Without a newer version for the game the answer is empty.
// updateInstall  {"update", "pendingFolder", "temporaryFolder"} -> {}
//                Unpacks it into the folder from where BSIPA installs at the next start of the game.
//
// The weekly challenge. The token may be empty; without it there is no ballot.
//
// challenge      {"token"} -> {"challenge": {"title", "isVoting", "phaseText", "songText", "licenceText", "entriesText",
//                "hint", "entries": [{"level", "text"}]}, "ballot": {"vote", "ownLevel"}}
//                Without a challenge the answer is empty. The ballot is only there while the player may vote; it holds the ids
//                of levels, or nothing.
// challengeVote  {"token", "level": its id} -> {"vote"}
//                A refusal is a failure in the site's words.
//
// Friends of the player. Relations are None, Sent, Received, Friends and Blocked. A person is {"id", "name", "letter", "color"};
// their picture is the letter, given as its Unicode number, on a circle of the colour, given as ARGB.
//
// friendList    {"token"} -> {"isUnlinked", "isOffered", "friends": [people with a "text"], "requests": [people]}
// friendPlays   {"token", "friend": their id, "name"} -> {"isUnlinked", "plays": [{"level", "difficulty", "text", "beatsYou"}]}
// friendSearch  {"token", "name"} -> {"isUnlinked", "players": [people with a "relation" and a "relationText"]}
// friendAct     {"token", "player": their id, "action": "Add", "Accept", "Decline" or "Remove"} -> {"isUnlinked", "relation"}
//
// Races and dares. An opponent is {"playId", "name", "accuracyText", "linkCode", "scoreToBeat"}; the last one is only there for
// dares. The token of the first two may be empty.
//
// raceChoices  {"token", "level": its id, "difficulty"} -> {"friends": [opponents], "others": [opponents], "own": an opponent}
// replay       {"token", "playId", "linkCode", "levelHash": the archive's SHA-256, "difficulty"} -> {}
//              See autochart_ghost.h for the recording. If asking again would not help, the answer is {"refusal"}.
// dareSent     {"token"} -> {"isUnlinked", "level", "difficulty", "opponent", "sentAt"}
//              Only "isUnlinked" if nobody sent one.
// dareLink     {"token", "playId"} -> {"address"}
//
// Sabers of the site. See autochart_saber.h for those in the folder.
//
// saberSearch   {"query", "page"} -> {"sabers": [{"id", "title", "maker", "downloads", "modelUrl", "modelSha256"}], "hasMore"}
// saberInstall  {"saber", "folder"} -> {}
//
// Null if the job could not start; error then says why. The error may be null if nobody wants to know.
AUTOCHART_API AutoChartJob* autochart_job_start(const char* kind, const char* request, char** error);
// How far it is, 0 to 1, and what it is doing. Both may be null.
AUTOCHART_API int32_t autochart_job_poll(AutoChartJob* job, double* fraction, char** step);
AUTOCHART_API void autochart_job_cancel(AutoChartJob* job);
// The answer of a job that succeeded, else the message for the player. Null while it runs.
AUTOCHART_API char* autochart_job_result(AutoChartJob* job);
// Copies up to capacity sound samples of a finished job and returns how many there are.
AUTOCHART_API int64_t autochart_job_samples(AutoChartJob* job, float* destination, int64_t capacity);
// Ends the use of the job. One that still runs is cancelled and cleans up after itself.
AUTOCHART_API void autochart_job_release(AutoChartJob* job);

// Which songs have a level and which one is next. The request is {"levelsFolder", "journal", level settings}.
// Null if it could not be opened; error then says why.
AUTOCHART_API AutoChartQueue* autochart_queue_open(const char* request, char** error);
// Commands are {"command": "show"}, {"command": "setSongs", "songs": [...]}, {"command": "setSettings", level settings},
// {"command": "failed", "song", "reason"}, and "request", "started", "succeeded" and "interrupted" with a "song".
// The answer is {"songs": [{"path", "title", "artist", "state", "failure", "levelFolder"}], "next", "isNextRequested"}
// after the command, or null with an error. States are Waiting, Importing, Ready, Removed and Failed.
AUTOCHART_API char* autochart_queue_send(AutoChartQueue* queue, const char* command, char** error);
AUTOCHART_API void autochart_queue_close(AutoChartQueue* queue);

#ifdef __cplusplus
}
#endif
