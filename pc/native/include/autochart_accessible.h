// Changes a level so that it can be played with one hand, sitting or without crouching. The rules of autochart_pc.h hold
// here too.
#pragma once

#include "autochart_pc.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum AutoChartObjectKind {
    AUTOCHART_OBJECT_NOTE = 0,
    AUTOCHART_OBJECT_ARC = 1,
    // Its tail is its last cell.
    AUTOCHART_OBJECT_CHAIN = 2,
    AUTOCHART_OBJECT_BOMB = 3,
    AUTOCHART_OBJECT_WALL = 4,
} AutoChartObjectKind;

// What a kind has no use for is left at 0.
typedef struct AutoChartLevelObject {
    double seconds;
    double beat;
    // Of the tail of an arc or a chain, or when a wall ends.
    double endSeconds;
    int32_t kind;
    // 0 left, 1 right.
    int32_t hand;
    int32_t column;
    int32_t row;
    // Numbered as in the game, up to 8 for any.
    int32_t direction;
    int32_t tailColumn;
    int32_t tailRow;
    int32_t tailDirection;
    int32_t width;
    int32_t height;
} AutoChartLevelObject;

typedef struct AutoChartAdaptedObject {
    // To the same hand's neighbouring notes; 0 if there is none.
    double secondsSinceLast;
    double secondsToNext;
    // False for objects that are taken out of the level.
    int32_t isKept;
    // False for objects that stay as they are; the rest is only valid if it is true.
    int32_t isChanged;
    int32_t hand;
    int32_t column;
    int32_t row;
    int32_t direction;
    int32_t tailColumn;
    int32_t tailRow;
    int32_t tailDirection;
    // How many notes lie below it in its column at the same time.
    int32_t jumpLayer;
    int32_t isArcHead;
    int32_t isArcTail;
    int32_t isChainHead;
} AutoChartAdaptedObject;

// The request is {"options": such as "left seated standing", "difficulty"}. The objects are in the order of the level, and the
// answers in the same order. False with an error if it did not work.
AUTOCHART_API int32_t autochart_level_adapt(const char* request, const AutoChartLevelObject* objects, int64_t count,
                                            AutoChartAdaptedObject* adapted, char** error);

#ifdef __cplusplus
}
#endif
