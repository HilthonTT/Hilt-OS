#pragma once

#include <stdint.h>

// Fonts for the desktop, which are already drawn: see tools/font. The order must be
// the same as in tools/font/Makefile.
typedef enum
{
  FONT_CAPTION, // for capital letters
  FONT_SMALL,
  FONT_NORMAL,
  FONT_BOLD,
  FONT_TITLE,
  FONT_HUGE,
  FONT_MONO, // 8 pixels wide
  FONT_COUNT,
} FontId;

typedef struct
{
  uint32_t Offset;
  uint8_t Width, Height;
  int8_t Left, Top; // position relative to the pen, which is on the baseline
  uint16_t Advance; // in 1/64 of a pixel
  uint16_t _Reserved;
} Glyph;

// Characters which don't exist are replaced by a question mark
const Glyph *FONT_GetGlyph(FontId font, char c);
const uint8_t *FONT_GetPixels(const Glyph *glyph); // one byte each: how much is covered

int FONT_GetAscent(FontId font); // from the top of the line to the baseline
int FONT_GetLineHeight(FontId font);
int FONT_GetTextWidth(FontId font, const char *text);
