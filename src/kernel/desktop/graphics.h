#pragma once

#include "font.h"
#include <stdbool.h>
#include <stdint.h>

// Drawing with transparency and smooth edges, to a buffer in memory. Colors are
// 0xAARRGGBB.

typedef struct
{
  int X, Y, Width, Height;
} Rect;

// Radius of each corner of a shape
typedef struct
{
  uint8_t TopLeft, TopRight, BottomLeft, BottomRight;
} Corners;

static inline Corners CORNERS_All(int radius)
{
  return (Corners){radius, radius, radius, radius};
}

// For the functions with small details: they use sixteenths of a pixel. The middle of the
// pixel x is at x * GFX_SUBPIXELS.
#define GFX_SUBPIXELS 16

bool RECT_Contains(Rect rect, int x, int y);
bool RECT_IsEmpty(Rect rect);
Rect RECT_Intersect(Rect a, Rect b);
Rect RECT_Union(Rect a, Rect b);
Rect RECT_Grow(Rect rect, int amount); // in all directions

// The background has the size of the screen. The blurred one is seen through the glass.
void GFX_Initialize(uint32_t *pixels, const uint32_t *background, const uint32_t *blurred, int width, int height);

// Nothing is drawn outside of the clip rectangle
void GFX_SetClip(Rect clip);
Rect GFX_GetClip(void);

void GFX_DrawBackground(void);
void GFX_FillRect(Rect rect, uint32_t color);
void GFX_FillRounded(Rect rect, int radius, uint32_t color);
void GFX_FillGradient(Rect rect, Corners corners, uint32_t top, uint32_t bottom);
void GFX_DrawOutline(Rect rect, Corners corners, uint32_t color); // brighter at the top
void GFX_FillCircle(int centerX, int centerY, int radius, uint32_t color);

// These use subpixels
void GFX_DrawStroke(int x1, int y1, int x2, int y2, int thickness, uint32_t color);
void GFX_DrawRing(int centerX, int centerY, int radius, int thickness, uint32_t color);
void GFX_FillPolygon(const int16_t (*points)[2], int count, int x, int y, uint32_t color);

// A panel through which the blurred background can be seen, with a color on top
void GFX_DrawGlass(Rect rect, Corners corners, uint32_t top, uint32_t bottom);
void GFX_DrawShadow(Rect rect, int radius, int size, uint8_t alpha);

// The image fills the rectangle: if the proportions are different, its borders are cut
void GFX_DrawImage(Rect rect, int radius, const uint32_t *pixels, int width, int height);

// The position is the top left corner of the line. Returns where the text ends.
int GFX_DrawText(int x, int y, FontId font, uint32_t color, const char *text);
void GFX_DrawTextCentered(Rect rect, FontId font, uint32_t color, const char *text);
void GFX_DrawTextRight(int right, int y, FontId font, uint32_t color, const char *text);

// Cuts the text if it's too long
void GFX_DrawTextLimited(int x, int y, int width, FontId font, uint32_t color, const char *text);

// A character of the terminal, 8x16 pixels
void GFX_DrawTerminalGlyph(int x, int y, const uint8_t *glyph, uint32_t color);

// Between two colors; the position goes from 0 to 255
uint32_t GFX_MixColors(uint32_t from, uint32_t to, uint32_t position);

uint32_t GFX_SquareRoot(uint32_t value);
