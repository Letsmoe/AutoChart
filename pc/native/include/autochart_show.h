// The light show a level brings along: works out what every moment of it looks like, and leaves the drawing to the game.
// The rules of autochart_pc.h hold here too. A show may be opened and closed on any thread, and is used from one at a time.
//
// All places are the game's: x to the right, y up, z away from the player.
#pragma once

#include "autochart_pc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct AutoChartShow AutoChartShow;

// Request: {"levelFolder", "characteristic", "difficulty", "beatsPerMinute", "isCalm"}, the names as in the level's
// Info.dat. Null without an error if this difficulty has no show.
AUTOCHART_API AutoChartShow* autochart_show_open(const char* request, char** error);
AUTOCHART_API void autochart_show_close(AutoChartShow* show);
// Answer: {"elements", "copies", "changesBrightness", "changesFog", "stageParts": [{"element", "copy", "duplicates", "isRelit"}]}.
// A stage part is what one copy of an element makes of the stage's own objects.
AUTOCHART_API char* autochart_show_describe(AutoChartShow* show, char** error);

// Takes a JSON list with the paths of objects of the stage, such as "BigMirrorEnvironment.[0]Environment.[7]Construction".
// Returns 0 if that failed.
AUTOCHART_API int32_t autochart_show_add_paths(AutoChartShow* show, const char* paths, char** error);
// A JSON list with the numbers of the paths an element looks for, counted from the first one that was added.
AUTOCHART_API char* autochart_show_find(AutoChartShow* show, int32_t element, char** error);

typedef struct AutoChartPose {
    float position[3];
    // x, y, z and w of a quaternion.
    float rotation[4];
    float scale[3];
} AutoChartPose;

// Names an object of the stage that these stage parts change, and where it rests. Its state then stands at the returned
// place among the targets of a frame; -1 if that failed.
AUTOCHART_API int32_t autochart_show_add_target(AutoChartShow* show, const int32_t* stageParts, int32_t count, int32_t isRelit,
                                                const AutoChartPose* rest, char** error);
// Takes {"hasInstances", "groups": [{"id", "lamps"}]} by rising id, once before the first frame. Returns 0 if that failed.
AUTOCHART_API int32_t autochart_show_set_stage(AutoChartShow* show, const char* stage, char** error);

// Colours are red, green and blue; 1 is full brightness.
typedef struct AutoChartMoment {
    double songSeconds;
    // Of a clock that goes on at the same speed however fast the song is played.
    double clockSeconds;
    // How long the last frame took, and how long one may take.
    double lastFrameSeconds;
    double frameSeconds;
    float left[3];
    float right[3];
    float white[3];
    float leftBoost[3];
    float rightBoost[3];
    // What the lights for the first five types of events show. A stage without lights for a type has a 0 in the second list.
    float eventLights[5][3];
    int32_t hasEventLight[5];
    int32_t ringCount;
    int32_t laserCount;
    int32_t unused;
    // Of the lamps of all groups, one after the other.
    const float* lamps;
    // In degrees, the nearest ones first.
    const float* ringTurns;
    const float* leftLaserTurns;
    const float* rightLaserTurns;
} AutoChartMoment;

typedef enum AutoChartTargetFlag {
    // What the show says about whether it can be seen. Neither: as the stage has it.
    AUTOCHART_TARGET_SHOWN = 1,
    AUTOCHART_TARGET_HIDDEN = 2,
    // What of its pose has to be set in this frame.
    AUTOCHART_TARGET_MOVES = 4,
    AUTOCHART_TARGET_TURNS = 8,
    AUTOCHART_TARGET_RESIZES = 16,
    // Where the show has it, whether or not that changed in this frame.
    AUTOCHART_TARGET_IS_MOVED = 32,
    AUTOCHART_TARGET_IS_RESIZED = 64,
    AUTOCHART_TARGET_IS_ELSEWHERE = 128,
    // Which of its lamps' brightness and colour the show decides.
    AUTOCHART_TARGET_HAS_BRIGHTNESS = 256,
    AUTOCHART_TARGET_HAS_COLOR = 512,
} AutoChartTargetFlag;

typedef struct AutoChartTarget {
    AutoChartPose pose;
    int32_t flags;
    float brightness;
    float color[3];
    // How much haze its tubes have, compared to usual.
    float glow;
} AutoChartTarget;

typedef struct AutoChartOptional {
    int32_t isSet;
    float value;
} AutoChartOptional;

// Pieces that take one call to draw.
typedef struct AutoChartBatch {
    // For autochart_piece_mesh.
    int32_t kind;
    // 0 shines through what is behind it, 1 hides it.
    int32_t material;
    int32_t count;
    int32_t unused;
    // Sixteen numbers each, column by column.
    const float* matrices;
    // Red, green, blue and strength.
    const float* colors;
} AutoChartBatch;

// Everything points into the show and holds until its next frame.
typedef struct AutoChartFrame {
    const AutoChartTarget* targets;
    const AutoChartBatch* batches;
    // Pieces that are painted over each other in the order of their triangles. A color is four bytes.
    const float* corners;
    const uint8_t* cornerColors;
    const int32_t* indices;
    int32_t targetCount;
    int32_t batchCount;
    int32_t cornerCount;
    int32_t indexCount;
    int32_t hasNewCorners;
    int32_t hasNewColors;
    int32_t hasNewIndices;
    // For autochart_piece_mesh.
    int32_t detail;
    // Of all lights of the stage, from 0 to 1.
    float stageBrightness;
    AutoChartOptional fogDensity;
    AutoChartOptional fogOffset;
    AutoChartOptional fogFloor;
    AutoChartOptional fogHeight;
    int32_t unused;
} AutoChartFrame;

// Returns 0 if that failed.
AUTOCHART_API int32_t autochart_show_update(AutoChartShow* show, const AutoChartMoment* moment, AutoChartFrame* frame, char** error);

typedef struct AutoChartMesh {
    const float* corners;
    const float* normals;
    const int32_t* indices;
    int32_t cornerCount;
    int32_t indexCount;
} AutoChartMesh;

// The mesh of a piece, detail 0 for the fine one and 1 for the coarse one. It stays as long as the library.
// Returns 0 if there is none.
AUTOCHART_API int32_t autochart_piece_mesh(int32_t kind, int32_t detail, AutoChartMesh* mesh);

#ifdef __cplusplus
}
#endif
