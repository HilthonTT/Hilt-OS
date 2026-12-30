#pragma once

#include "themes.h"

#define WALLPAPER_DIRECTORY "/pictures"
#define WALLPAPER_WAVES "waves" // instead of a path: drawn with the colors of the theme

// Fills the screen with an image, and makes a blurred version for the glass panels. If the
// image can't be used, or if the path is WALLPAPER_WAVES, the waves are used.
void WALLPAPER_Load(const char *path, const Theme *theme, uint32_t *pixels, uint32_t *blurred, int width, int height);

void WALLPAPER_DrawWaves(const Theme *theme, uint32_t *pixels, int width, int height);
