#pragma once

#include "style.h"

// The colors that the user can choose

typedef struct
{
  const char *Name;
  Style Style;
  uint32_t WaveDark, WaveLight; // of the wallpaper, 0xRRGGBB
} Theme;

#define THEME_COUNT 3

extern const Theme g_Themes[THEME_COUNT];

int THEME_Find(const char *name); // -1 if it doesn't exist
