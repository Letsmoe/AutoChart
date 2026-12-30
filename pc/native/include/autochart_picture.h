// Pictures that stand for players. The rules of autochart_pc.h hold here too.
#pragma once

#include "autochart_pc.h"

#ifdef __cplusplus
extern "C" {
#endif

// Draws a white letter on a circle. The letter is a Unicode number and the colour an ARGB one, as the friends' jobs answer
// with them. Writes size * size pixels of red, green, blue and alpha, the bottom row first. Returns 0 if that failed.
AUTOCHART_API int32_t autochart_player_picture(uint32_t letter, uint32_t color, int32_t size, uint8_t* pixels);

#ifdef __cplusplus
}
#endif
