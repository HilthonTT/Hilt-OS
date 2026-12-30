#include "icons.h"
#include "graphics.h"
#include "style.h"
#include <core/arrays.h>
#include <core/minmax.h>
#include <stddef.h>

// Icons are drawn with shapes, so they don't need any image

#define SUB GFX_SUBPIXELS

// ---- Symbols ----

// Lines from one point to the next; 0xFF starts another one. The points go from 0 to 32.
#define NEXT 0xFF
#define END 0xFE
#define MAX_POINTS 64
#define SYMBOL_GRID 32

static const uint8_t g_SymbolLines[SYMBOL_COUNT][MAX_POINTS] = {
    [SYMBOL_HOME] = {4, 15, 16, 5, 28, 15, NEXT, 7, 13, 7, 27, 25, 27, 25, 13, END},
    [SYMBOL_FOLDER] = {4, 26, 4, 7, 12, 7, 15, 11, 28, 11, 28, 26, 4, 26, END},
    [SYMBOL_PROGRAM] = {6, 8, 14, 16, 6, 24, NEXT, 17, 25, 27, 25, END},
    [SYMBOL_DOCUMENT] = {7, 4, 19, 4, 25, 10, 25, 28, 7, 28, 7, 4, NEXT, 12, 16, 20, 16, NEXT, 12, 22, 20, 22, END},
    [SYMBOL_PICTURE] = {4, 6, 28, 6, 28, 26, 4, 26, 4, 6, NEXT, 5, 24, 12, 16, 17, 21, 21, 17, 27, 23, NEXT, 21, 11, 21, 11, END},
    [SYMBOL_BRUSH] = {28, 4, 15, 17, NEXT, 14, 18, 8, 20, 9, 25, 4, 28, 12, 28, 17, 22, 14, 18, END},
    [SYMBOL_COMPUTER] = {4, 5, 28, 5, 28, 21, 4, 21, 4, 5, NEXT, 16, 22, 16, 27, NEXT, 10, 27, 22, 27, END},
    [SYMBOL_DISK] = {4, 18, 8, 6, 24, 6, 28, 18, 28, 26, 4, 26, 4, 18, 28, 18, NEXT, 22, 22, 23, 22, END},
    [SYMBOL_PLUS] = {16, 6, 16, 26, NEXT, 6, 16, 26, 16, END},
    [SYMBOL_CLOSE] = {8, 8, 24, 24, NEXT, 24, 8, 8, 24, END},
    [SYMBOL_MAXIMIZE] = {8, 8, 24, 8, 24, 24, 8, 24, 8, 8, END},
    [SYMBOL_RESTORE] = {7, 12, 20, 12, 20, 25, 7, 25, 7, 12, NEXT, 12, 8, 25, 8, 25, 20, END},
    [SYMBOL_MINIMIZE] = {8, 17, 24, 17, END},
    [SYMBOL_LEFT] = {19, 8, 11, 16, 19, 24, END},
    [SYMBOL_RIGHT] = {13, 8, 21, 16, 13, 24, END},
    [SYMBOL_BACKSPACE] = {27, 16, 5, 16, NEXT, 13, 8, 5, 16, 13, 24, END},
    [SYMBOL_ACTIVITY] = {3, 17, 9, 17, 13, 6, 19, 27, 23, 17, 29, 17, END},
    [SYMBOL_SEARCH] = {21, 21, 28, 28, END}, // and a ring
    [SYMBOL_POWER] = {16, 4, 16, 15, NEXT, 10, 7, 6, 12, 5, 18, 8, 24, 13, 27, 19, 27, 24, 24, 27, 18, 26, 12, 22, 7, END},
    [SYMBOL_KEYBOARD] = {3, 8, 29, 8, 29, 24, 3, 24, 3, 8, NEXT, 8, 13, 9, 13, NEXT, 14, 13, 15, 13, NEXT, 20, 13, 21, 13, NEXT, 10, 19, 22, 19, END},
    [SYMBOL_CAMERA] = {3, 10, 10, 10, 12, 6, 20, 6, 22, 10, 29, 10, 29, 26, 3, 26, 3, 10, END}, // and a ring
    [SYMBOL_TILES] = {4, 5, 28, 5, 28, 27, 4, 27, 4, 5, NEXT, 16, 5, 16, 27, NEXT, 16, 16, 28, 16, END},
    [SYMBOL_FLAG] = {9, 28, 9, 5, 24, 11, 9, 17, END},
    [SYMBOL_MINE] = {16, 3, 16, 29, NEXT, 3, 16, 29, 16, NEXT, 7, 7, 25, 25, NEXT, 25, 7, 7, 25, END}, // and a ring
    [SYMBOL_PENCIL] = {5, 27, 7, 20, 22, 5, 27, 10, 12, 25, 5, 27, NEXT, 19, 9, 23, 13, END},
    [SYMBOL_CALCULATOR] = {6, 3, 26, 3, 26, 29, 6, 29, 6, 3, NEXT, 11, 9, 21, 9, NEXT, 12, 17, 12, 17, NEXT, 20, 17, 20, 17, NEXT, 12, 23, 12, 23, NEXT, 20, 23, 20, 23, END},
    [SYMBOL_SLIDERS] = {4, 8, 28, 8, NEXT, 4, 16, 28, 16, NEXT, 4, 24, 28, 24, NEXT, 11, 5, 11, 11, NEXT, 21, 13, 21, 19, NEXT, 14, 21, 14, 27, END},
    [SYMBOL_BLOCKS] = {11, 5, 21, 5, 21, 15, 30, 15, 30, 25, 2, 25, 2, 15, 11, 15, 11, 5, NEXT, 11, 15, 21, 15, NEXT, 11, 15, 11, 25, NEXT, 21, 15, 21, 25, END},
    [SYMBOL_SNAKE] = {5, 7, 23, 7, 26, 9, 26, 14, 23, 16, 9, 16, 6, 18, 6, 23, 9, 25, 21, 25, NEXT, 27, 25, 27, 25, END},
    [SYMBOL_GLIDER] = {16, 7, 16, 7, NEXT, 25, 16, 25, 16, NEXT, 7, 25, 7, 25, NEXT, 16, 25, 16, 25, NEXT, 25, 25, 25, 25, END},
    [SYMBOL_CODE] = {10, 8, 3, 16, 10, 24, NEXT, 22, 8, 29, 16, 22, 24, NEXT, 18, 6, 14, 26, END},
    [SYMBOL_QUESTION] = {9, 11, 11, 6, 16, 4, 21, 6, 23, 11, 21, 15, 16, 18, 16, 21, NEXT, 16, 27, 16, 27, END},
    [SYMBOL_WAVES] = {3, 10, 9, 6, 16, 10, 23, 14, 29, 10, NEXT, 3, 18, 9, 14, 16, 18, 23, 22, 29, 18, NEXT, 3, 26, 9, 22, 16, 26, 23, 30, 29, 26, END},
    [SYMBOL_LOGO] = {END}, // it is filled: see DrawLogo
    [SYMBOL_THEME] = {16, 5, 16, 27, NEXT, 20, 7, 20, 25, NEXT, 24, 10, 24, 22, END}, // and a ring
    [SYMBOL_CALENDAR] = {4, 7, 28, 7, 28, 28, 4, 28, 4, 7, NEXT, 4, 13, 28, 13, NEXT, 10, 3, 10, 7, NEXT, 22, 3, 22, 7, END},
};

typedef struct
{
  uint8_t X, Y, Radius; // 0 if there isn't any
} Ring;

static const Ring g_SymbolRings[SYMBOL_COUNT] = {
    [SYMBOL_SEARCH] = {14, 14, 9},
    [SYMBOL_CAMERA] = {16, 17, 5},
    [SYMBOL_MINE] = {16, 16, 8},
    [SYMBOL_THEME] = {16, 16, 12},
};

// An H made of two blades, with a guard between them. The same as docs/images/logo.svg.
static void DrawLogo(int x, int y, int size, uint32_t color)
{
  static const uint8_t parts[][4][2] = {
      {{5, 9}, {11, 3}, {11, 29}, {5, 29}},
      {{21, 3}, {27, 3}, {27, 23}, {21, 29}},
      {{10, 16}, {22, 11}, {22, 17}, {10, 22}},
  };
  for (size_t i = 0; i < SIZE(parts); i++)
  {
    int16_t points[4][2];
    for (int j = 0; j < 4; j++)
    {
      points[j][0] = parts[i][j][0] * size * SUB / SYMBOL_GRID;
      points[j][1] = parts[i][j][1] * size * SUB / SYMBOL_GRID;
    }
    GFX_FillPolygon(points, 4, x * SUB - SUB / 2, y * SUB - SUB / 2, color);
  }
}

static int GetThickness(SymbolId symbol, int size)
{
  int thickness = max(size * SUB * 3 / 32, SUB * 5 / 4); // 1.5 pixels for the normal size
  return (symbol == SYMBOL_GLIDER) ? 2 * thickness : thickness;
}

void SYMBOL_DrawScaled(SymbolId symbol, int x, int y, int size, uint32_t color)
{
  const uint8_t *point = g_SymbolLines[symbol];
  const Ring *ring = &g_SymbolRings[symbol];
  int thickness = GetThickness(symbol, size);
  int previousX = 0, previousY = 0;
  bool hasPrevious = false;

  if (RECT_IsEmpty(RECT_Intersect(GFX_GetClip(), RECT_Grow((Rect){x, y, size, size}, 2))))
  {
    return;
  }

  if (symbol == SYMBOL_LOGO)
  {
    DrawLogo(x, y, size, color);
  }
  while (*point != END)
  {
    if (*point == NEXT)
    {
      hasPrevious = false;
      point++;
      continue;
    }
    int pointX = x * SUB + point[0] * size * SUB / SYMBOL_GRID - SUB / 2;
    int pointY = y * SUB + point[1] * size * SUB / SYMBOL_GRID - SUB / 2;
    if (hasPrevious)
    {
      GFX_DrawStroke(previousX, previousY, pointX, pointY, thickness, color);
    }
    previousX = pointX;
    previousY = pointY;
    hasPrevious = true;
    point += 2;
  }

  if (ring->Radius > 0)
  {
    GFX_DrawRing(x * SUB + ring->X * size * SUB / SYMBOL_GRID - SUB / 2, y * SUB + ring->Y * size * SUB / SYMBOL_GRID - SUB / 2,
                 ring->Radius * size * SUB / SYMBOL_GRID, thickness, color);
  }
}

void SYMBOL_Draw(SymbolId symbol, int x, int y, uint32_t color)
{
  SYMBOL_DrawScaled(symbol, x, y, SYMBOL_SIZE, color);
}

// ---- Applications ----

typedef enum
{
  TILE_BLACK,
  TILE_GRAY,
  TILE_WHITE,
} Tile;

static const struct
{
  uint32_t Top, Bottom, Symbol;
} g_Tiles[] = {
    [TILE_BLACK] = {0xFF3A3A3F, 0xFF161618, 0xFFFFFFFF},
    [TILE_GRAY] = {0xFF8E8E97, 0xFF5E5E66, 0xFFFFFFFF},
    [TILE_WHITE] = {0xFFFFFFFF, 0xFFD3D3D9, 0xFF1A1A1D},
};

static const struct
{
  SymbolId Symbol;
  Tile Tile;
} g_Apps[ICON_APP_COUNT] = {
    [ICON_LAUNCHER] = {SYMBOL_LOGO, TILE_WHITE},
    [ICON_TERMINAL] = {SYMBOL_PROGRAM, TILE_BLACK},
    [ICON_FILES] = {SYMBOL_FOLDER, TILE_WHITE},
    [ICON_NOTES] = {SYMBOL_PENCIL, TILE_GRAY},
    [ICON_PICTURES] = {SYMBOL_PICTURE, TILE_BLACK},
    [ICON_PAINT] = {SYMBOL_BRUSH, TILE_WHITE},
    [ICON_MONITOR] = {SYMBOL_ACTIVITY, TILE_BLACK},
    [ICON_CALCULATOR] = {SYMBOL_CALCULATOR, TILE_GRAY},
    [ICON_SETTINGS] = {SYMBOL_SLIDERS, TILE_WHITE},
    [ICON_TETRIS] = {SYMBOL_BLOCKS, TILE_BLACK},
    [ICON_MINES] = {SYMBOL_MINE, TILE_GRAY},
    [ICON_SNAKE] = {SYMBOL_SNAKE, TILE_WHITE},
    [ICON_LIFE] = {SYMBOL_GLIDER, TILE_BLACK},
    [ICON_BASIC] = {SYMBOL_CODE, TILE_GRAY},
    [ICON_GUESS] = {SYMBOL_QUESTION, TILE_WHITE},
    [ICON_GRADIENT] = {SYMBOL_WAVES, TILE_BLACK},
};

void ICON_DrawScaled(IconId icon, int x, int y, int size)
{
  Rect rect = {x, y, size, size};
  Corners corners = CORNERS_All(size * 7 / 32);
  int symbolSize = size * 9 / 16;
  Tile tile = g_Apps[icon].Tile;

  if (RECT_IsEmpty(RECT_Intersect(GFX_GetClip(), rect)))
  {
    return;
  }
  GFX_FillGradient(rect, corners, g_Tiles[tile].Top, g_Tiles[tile].Bottom);
  GFX_DrawOutline(rect, corners, (tile == TILE_WHITE) ? 0x18000000 : 0x28FFFFFF);
  SYMBOL_DrawScaled(g_Apps[icon].Symbol, x + (size - symbolSize) / 2, y + (size - symbolSize) / 2, symbolSize, g_Tiles[tile].Symbol);
}

// ---- Files ----

static void FillBox(int x, int y, int width, int height, int radius, uint32_t top, uint32_t bottom)
{
  GFX_FillGradient((Rect){x, y, width, height}, CORNERS_All(radius), top, bottom);
}

static void DrawFolder(int x, int y)
{
  FillBox(x + 4, y + 7, 19, 14, 4, 0xFF6D6D75, 0xFF6D6D75);
  FillBox(x + 4, y + 11, 40, 28, 4, 0xFF6D6D75, 0xFF6D6D75);
  FillBox(x + 4, y + 16, 40, 25, 4, 0xFFC9C9D0, 0xFF92929B);
  GFX_DrawOutline((Rect){x + 4, y + 16, 40, 25}, CORNERS_All(4), 0x50FFFFFF);
}

static void DrawPaper(int x, int y)
{
  static const int16_t shape[][2] = {{0, 0}, {21 * SUB, 0}, {31 * SUB, 10 * SUB}, {31 * SUB, 40 * SUB}, {0, 40 * SUB}};
  static const int16_t fold[][2] = {{21 * SUB, 0}, {31 * SUB, 10 * SUB}, {21 * SUB, 10 * SUB}};
  GFX_DrawShadow((Rect){x + 8, y + 4, 31, 40}, 1, 4, 60);
  GFX_FillPolygon(shape, SIZE(shape), (x + 8) * SUB, (y + 4) * SUB, 0xFFF6F6F8);
  GFX_FillPolygon(fold, SIZE(fold), (x + 8) * SUB, (y + 4) * SUB, 0xFFBDBDC5);
}

static void DrawDocument(int x, int y)
{
  DrawPaper(x, y);
  for (int i = 0; i < 5; i++)
  {
    GFX_FillRect((Rect){x + 13, y + 20 + i * 4, (i == 4) ? 12 : 21, 2}, 0xFFA3A3AD);
  }
}

static void DrawPicture(int x, int y)
{
  static const int16_t far[][2] = {{0, 0}, {11 * SUB, -14 * SUB}, {22 * SUB, 0}};
  static const int16_t near[][2] = {{12 * SUB, 0}, {23 * SUB, -10 * SUB}, {34 * SUB, 0}};

  FillBox(x + 3, y + 7, 42, 34, 4, 0xFFFFFFFF, 0xFFE6E6EB);
  FillBox(x + 6, y + 10, 36, 28, 2, 0xFF55555D, 0xFFB4B4BD);
  GFX_FillCircle(x + 32, y + 18, 3, 0xFFFFFFFF);
  GFX_FillPolygon(far, 3, (x + 7) * SUB, (y + 37) * SUB, 0xFF3A3A40);
  GFX_FillPolygon(near, 3, (x + 7) * SUB, (y + 37) * SUB, 0xFF1F1F23);
}

static void DrawProgram(int x, int y)
{
  FillBox(x + 4, y + 6, 40, 36, 6, 0xFF45454B, 0xFF19191C);
  GFX_DrawOutline((Rect){x + 4, y + 6, 40, 36}, CORNERS_All(6), 0x40FFFFFF);
  SYMBOL_DrawScaled(SYMBOL_PROGRAM, x + 12, y + 12, 24, 0xFFFFFFFF);
}

void ICON_Draw(IconId icon, int x, int y)
{
  static void (*const functions[])(int x, int y) = {
      [ICON_FOLDER] = DrawFolder,
      [ICON_DOCUMENT] = DrawDocument,
      [ICON_PICTURE] = DrawPicture,
      [ICON_PROGRAM] = DrawProgram,
  };

  if (icon < ICON_APP_COUNT)
  {
    ICON_DrawScaled(icon, x, y, ICON_SIZE);
  }
  else if (!RECT_IsEmpty(RECT_Intersect(GFX_GetClip(), RECT_Grow((Rect){x, y, ICON_SIZE, ICON_SIZE}, 4))))
  {
    functions[icon](x, y);
  }
}
