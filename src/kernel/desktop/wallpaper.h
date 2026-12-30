#pragma once

#include <stdbool.h>
#include <stdint.h>

#define WALLPAPER_DIRECTORY "/pictures"
#define WALLPAPER_DEFAULT WALLPAPER_DIRECTORY "/dusk.jpg"

// Fills the screen with an image, and makes a blurred version for the glass panels.
// False if the image can't be used: then it is only a gradient.
bool WALLPAPER_Load(const char *path, uint32_t *pixels, uint32_t *blurred, int width, int height);
