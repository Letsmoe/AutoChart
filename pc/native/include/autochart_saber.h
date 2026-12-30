// The player's sabers: which one is chosen, and what a saber is drawn from. The rules of autochart_pc.h hold here too.
//
// Places are those of the game's saber, in metres: z points along the blade. Colours are red, green and blue from 0 to 1.
#pragma once

#include "autochart_pc.h"

#ifdef __cplusplus
extern "C" {
#endif

// The sabers in a folder and the player's choice. Every request names the "folder" and a "command":
// {"command": "show"}, {"command": "remove", "id"} and
// {"command": "choose", "saber": {"source", "id"}, "colors": {"left": [r, g, b], "right": [r, g, b]}}; the colours may be missing.
// The answer is {"own": [{"id", "title", "description"}], "installed": [{"id", "title", "maker"}], "saber", "colors",
// "ownColors": the ones to begin with, "usualColors": what most levels have} after the command, or null with an error.
// Sources are Game, Level, Own and Site.
AUTOCHART_API char* autochart_shelf_send(const char* request, char** error);

typedef struct AutoChartSaber AutoChartSaber;

// Request: {"folder", "saber": {"source", "id"}, "levelFolder"}. The last one is for the source Level and may be missing.
// Null without an error for the game's saber, also if the chosen one is not there or is damaged.
AUTOCHART_API AutoChartSaber* autochart_saber_open(const char* request, char** error);
AUTOCHART_API void autochart_saber_close(AutoChartSaber* saber);

AUTOCHART_API int32_t autochart_saber_texture_count(AutoChartSaber* saber);
// Copies up to capacity bytes of a PNG file and returns how many there are.
AUTOCHART_API int64_t autochart_saber_texture(AutoChartSaber* saber, int32_t index, uint8_t* destination, int64_t capacity);

// Where a texture was put in the picture that holds all of them, from its bottom left corner.
typedef struct AutoChartTextureArea {
    float x;
    float y;
    float width;
    float height;
} AutoChartTextureArea;

// Has to come before the four functions below. One area for each texture and a last one for a white spot; a saber without
// textures has one area. With isGlowApart, what shines is left out here and is found with autochart_saber_glow.
// Returns 0 if that failed.
AUTOCHART_API int32_t autochart_saber_lay_out(AutoChartSaber* saber, const AutoChartTextureArea* areas, int32_t areaCount,
                                              int32_t isGlowApart, int32_t* cornerCount, int32_t* indexCount, char** error);
// Three numbers for each corner, and two for its place in the picture.
AUTOCHART_API void autochart_saber_corners(AutoChartSaber* saber, float* positions, float* texturePlaces);
// Red, green, blue and alpha of each corner, in the colour of the saber's hand and of the other one.
AUTOCHART_API void autochart_saber_colors(AutoChartSaber* saber, const float* own, const float* other, uint8_t* colors);
// The triangles from back to front for an eye in the saber's own space.
AUTOCHART_API void autochart_saber_sort(AutoChartSaber* saber, const float* eye, int32_t* indices);
// The parts that shine in the colour of the saber's hand, or of the other one: three corners a triangle, three numbers a
// corner. Copies up to capacity corners and returns how many there are.
AUTOCHART_API int32_t autochart_saber_glow(AutoChartSaber* saber, int32_t isOwn, float* positions, float* normals, int32_t capacity);

#ifdef __cplusplus
}
#endif
