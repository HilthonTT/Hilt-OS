#include "icons.h"
#include "window.h"
#include <core/arrays.h>
#include <stddef.h>

// Icons are drawn with shapes, so they don't need any image

#define ICON_RADIUS 12
#define WHITE 0xFFFFFFFF
#define SUB GFX_SUBPIXELS

static void DrawBase(int x, int y, uint32_t top, uint32_t bottom)
{
  Rect rect = {x, y, ICON_SIZE, ICON_SIZE};
  GFX_FillGradient(rect, CORNERS_All(ICON_RADIUS), top, bottom);
  GFX_DrawOutline(rect, CORNERS_All(ICON_RADIUS), 0x38FFFFFF);
}

static void DrawWhiteBase(int x, int y)
{
  DrawBase(x, y, 0xFFFFFFFF, 0xFFE4E4E9);
}

static void DrawLine(int x1, int y1, int x2, int y2, int thickness, uint32_t color)
{
  GFX_DrawStroke(x1 * SUB, y1 * SUB, x2 * SUB, y2 * SUB, thickness * SUB, color);
}

static void FillBox(int x, int y, int width, int height, int radius, uint32_t top, uint32_t bottom)
{
  GFX_FillGradient((Rect){x, y, width, height}, CORNERS_All(radius), top, bottom);
}

// ---- Applications ----

static void DrawLauncher(int x, int y)
{
  DrawBase(x, y, 0xFFFF8A3D, 0xFFEF4A18);
  // the H of the logo
  FillBox(x + 12, y + 12, 8, 24, 3, WHITE, 0xFFFFE9DD);
  FillBox(x + 28, y + 12, 8, 24, 3, WHITE, 0xFFFFE9DD);
  FillBox(x + 17, y + 20, 14, 8, 0, 0xFFFFF7F3, 0xFFFFF1E9);
}

static void DrawTerminal(int x, int y)
{
  DrawBase(x, y, 0xFF4A4C55, 0xFF17181C);
  DrawLine(x + 13, y + 16, x + 20, y + 23, 3, UI_ACCENT);
  DrawLine(x + 20, y + 23, x + 13, y + 30, 3, UI_ACCENT);
  DrawLine(x + 25, y + 32, x + 34, y + 32, 3, WHITE);
}

static void DrawFolderShape(int x, int y, int width, int height, uint32_t back, uint32_t top, uint32_t bottom)
{
  FillBox(x, y, width * 45 / 100, height / 2, 4, back, back);
  FillBox(x, y + height * 14 / 100, width, height * 80 / 100, 5, back, back);
  FillBox(x, y + height * 30 / 100, width, height - height * 30 / 100, 5, top, bottom);
}

static void DrawFiles(int x, int y)
{
  DrawBase(x, y, 0xFFFFC14D, 0xFFF08A1D);
  DrawFolderShape(x + 9, y + 12, 30, 24, 0xFFFFE3B0, WHITE, 0xFFFFF1DA);
}

static void DrawTextLines(int x, int y, int count, int width, int space, uint32_t color)
{
  for (int i = 0; i < count; i++)
  {
    GFX_FillRect((Rect){x, y + i * space, (i == count - 1) ? width * 3 / 5 : width, 2}, color);
  }
}

static void DrawNotes(int x, int y)
{
  DrawBase(x, y, 0xFFFFF6C9, 0xFFFFE27A);
  GFX_FillGradient((Rect){x, y, ICON_SIZE, 13}, (Corners){ICON_RADIUS, ICON_RADIUS, 0, 0}, 0xFFFFC933, 0xFFF9B115);
  DrawTextLines(x + 11, y + 21, 4, 26, 6, 0xFFB9964A);
}

static void DrawLandscape(int x, int y, int width, int height, int radius)
{
  Rect rect = {x, y, width, height};
  Rect clip = GFX_GetClip();
  int bottom = y + height;
  int16_t far[3][2] = {{0, 0}, {width * 5, -height * 9}, {width * 11, 0}};
  int16_t near[3][2] = {{width * 5, 0}, {width * 11, -height * 7}, {width * 17, 0}};

  GFX_FillGradient(rect, CORNERS_All(radius), 0xFF7A5BB5, 0xFFFF9A5A);
  GFX_FillCircle(x + width * 7 / 10, y + height * 3 / 10, height / 9 + 1, 0xFFFFF0C9);
  GFX_SetClip(RECT_Intersect(clip, rect));
  GFX_FillPolygon(far, 3, x * SUB, (bottom - 3) * SUB, 0xFF5A3A6E);
  GFX_FillPolygon(near, 3, x * SUB, (bottom - 3) * SUB, 0xFF35234A);
  GFX_SetClip(clip);
  GFX_FillGradient((Rect){x, bottom - 4, width, 4}, (Corners){0, 0, radius > 4 ? 4 : radius, radius > 4 ? 4 : radius}, 0xFF35234A, 0xFF35234A);
}

static void DrawPictures(int x, int y)
{
  DrawWhiteBase(x, y);
  DrawLandscape(x + 7, y + 9, 34, 30, 6);
}

static void DrawCalculator(int x, int y)
{
  DrawWhiteBase(x, y);
  uint32_t color = 0xFF4A4C55;
  DrawLine(x + 11, y + 16, x + 19, y + 16, 3, color); // +
  DrawLine(x + 15, y + 12, x + 15, y + 20, 3, color);
  DrawLine(x + 28, y + 16, x + 36, y + 16, 3, color); // -
  DrawLine(x + 12, y + 29, x + 18, y + 35, 3, color); // x
  DrawLine(x + 18, y + 29, x + 12, y + 35, 3, color);
  GFX_FillCircle(x + 32, y + 32, 8, UI_ACCENT_DARK);
  DrawLine(x + 29, y + 30, x + 34, y + 30, 2, WHITE); // =
  DrawLine(x + 29, y + 33, x + 34, y + 33, 2, WHITE);
}

static void DrawSettings(int x, int y)
{
  static const int8_t teeth[8][2] = {{16, 0}, {11, 11}, {0, 16}, {-11, 11}, {-16, 0}, {-11, -11}, {0, -16}, {11, -11}};
  int centerX = (x + 24) * SUB - SUB / 2;
  int centerY = (y + 24) * SUB - SUB / 2;

  DrawBase(x, y, 0xFFA5A9B4, 0xFF5D606B);
  for (size_t i = 0; i < SIZE(teeth); i++)
  {
    GFX_DrawStroke(centerX + teeth[i][0] * 9, centerY + teeth[i][1] * 9, centerX + teeth[i][0] * 13,
                   centerY + teeth[i][1] * 13, 5 * SUB, WHITE);
  }
  GFX_DrawRing(centerX, centerY, 8 * SUB, 6 * SUB, WHITE);
}

static void DrawPower(int x, int y)
{
  int centerX = (x + 24) * SUB - SUB / 2;

  DrawBase(x, y, 0xFF3A3B42, 0xFF202126);
  GFX_DrawRing(centerX, (y + 25) * SUB, 10 * SUB, 3 * SUB, UI_ERROR);
  FillBox(x + 19, y + 11, 10, 10, 0, 0xFF34353B, 0xFF313238);
  GFX_DrawStroke(centerX, (y + 13) * SUB, centerX, (y + 23) * SUB, 3 * SUB, UI_ERROR);
}

typedef struct
{
  uint8_t X, Y;
  uint32_t Color;
} Block;

static void DrawBlocks(int x, int y, const Block *blocks, int count, int size)
{
  for (int i = 0; i < count; i++)
  {
    uint32_t color = blocks[i].Color;
    FillBox(x + blocks[i].X * (size + 1), y + blocks[i].Y * (size + 1), size, size, 2, GFX_MixColors(color, WHITE, 50), color);
  }
}

static void DrawTetris(int x, int y)
{
  static const Block blocks[] = {
      {1, 0, 0xFFFFC94D}, {0, 1, 0xFFFFC94D}, {1, 1, 0xFFFFC94D}, {2, 1, 0xFFFFC94D},
      {0, 2, 0xFFFF7A5C}, {1, 2, WHITE}, {2, 2, WHITE}};
  DrawBase(x, y, 0xFF9B6BF2, 0xFF5B32B8);
  DrawBlocks(x + 9, y + 9, blocks, SIZE(blocks), 9);
}

static void DrawSnake(int x, int y)
{
  static const Block blocks[] = {
      {0, 1, WHITE}, {0, 2, WHITE}, {1, 2, WHITE}, {2, 2, WHITE}, {2, 1, WHITE}, {2, 0, WHITE}, {0, 0, 0xFFFF6B5C}};
  DrawBase(x, y, 0xFF6BD67F, 0xFF23934A);
  DrawBlocks(x + 9, y + 9, blocks, SIZE(blocks), 9);
}

static void DrawLife(int x, int y)
{
  static const Block blocks[] = {{1, 0, WHITE}, {2, 1, WHITE}, {0, 2, WHITE}, {1, 2, WHITE}, {2, 2, WHITE}};
  DrawBase(x, y, 0xFF3FCFBF, 0xFF0F8579);
  DrawBlocks(x + 9, y + 9, blocks, SIZE(blocks), 9);
}

static void DrawLabel(int x, int y, FontId font, uint32_t color, const char *text)
{
  GFX_DrawTextCentered((Rect){x, y, ICON_SIZE, ICON_SIZE}, font, color, text);
}

static void DrawBasic(int x, int y)
{
  DrawBase(x, y, 0xFFFF6F91, 0xFFC72C5B);
  DrawLabel(x, y - 7, FONT_BOLD, WHITE, "10");
  DrawLabel(x, y + 8, FONT_BOLD, 0xFFFFD3DE, "RUN");
}

static void DrawGuess(int x, int y)
{
  DrawBase(x, y, 0xFFFFA64D, 0xFFE0601C);
  DrawLabel(x, y, FONT_HUGE, WHITE, "?");
}

static void DrawGradient(int x, int y)
{
  DrawBase(x, y, 0xFFFFC94D, 0xFFD6336C);
  int center = (y + 24) * SUB;
  for (int i = 0; i < 3; i++)
  {
    int top = center + (i - 1) * 9 * SUB;
    GFX_DrawStroke((x + 10) * SUB, top + 2 * SUB, (x + 19) * SUB, top - 2 * SUB, 3 * SUB, 0xE0FFFFFF);
    GFX_DrawStroke((x + 19) * SUB, top - 2 * SUB, (x + 28) * SUB, top + 2 * SUB, 3 * SUB, 0xE0FFFFFF);
    GFX_DrawStroke((x + 28) * SUB, top + 2 * SUB, (x + 37) * SUB, top - 2 * SUB, 3 * SUB, 0xE0FFFFFF);
  }
}

// ---- Files ----

static void DrawFolder(int x, int y)
{
  DrawFolderShape(x + 3, y + 5, 42, 37, 0xFFD9801F, 0xFFFFCB62, 0xFFF59A2B);
  GFX_DrawOutline((Rect){x + 3, y + 16, 42, 26}, CORNERS_All(5), 0x38FFFFFF);
}

static void DrawPaper(int x, int y)
{
  static const int16_t shape[][2] = {{0, 0}, {21 * SUB, 0}, {31 * SUB, 10 * SUB}, {31 * SUB, 40 * SUB}, {0, 40 * SUB}};
  static const int16_t fold[][2] = {{21 * SUB, 0}, {31 * SUB, 10 * SUB}, {21 * SUB, 10 * SUB}};
  GFX_FillPolygon(shape, SIZE(shape), (x + 8) * SUB, (y + 4) * SUB, 0xFFF4F4F7);
  GFX_FillPolygon(fold, SIZE(fold), (x + 8) * SUB, (y + 4) * SUB, 0xFFC5C6CE);
}

static void DrawDocument(int x, int y)
{
  DrawPaper(x, y);
  DrawTextLines(x + 13, y + 20, 5, 21, 4, 0xFFA9ABB6);
}

static void DrawPicture(int x, int y)
{
  FillBox(x + 3, y + 7, 42, 34, 5, 0xFFFFFFFF, 0xFFE9E9EE);
  DrawLandscape(x + 6, y + 10, 36, 28, 3);
}

static void DrawProgram(int x, int y)
{
  FillBox(x + 4, y + 6, 40, 36, 8, 0xFF50525C, 0xFF1D1E23);
  GFX_DrawOutline((Rect){x + 4, y + 6, 40, 36}, CORNERS_All(8), 0x38FFFFFF);
  DrawLine(x + 13, y + 18, x + 19, y + 24, 3, UI_ACCENT);
  DrawLine(x + 19, y + 24, x + 13, y + 30, 3, UI_ACCENT);
  DrawLine(x + 23, y + 31, x + 32, y + 31, 3, WHITE);
}

void ICON_Draw(IconId icon, int x, int y)
{
  static void (*const functions[])(int x, int y) = {
      [ICON_LAUNCHER] = DrawLauncher,
      [ICON_TERMINAL] = DrawTerminal,
      [ICON_FILES] = DrawFiles,
      [ICON_NOTES] = DrawNotes,
      [ICON_PICTURES] = DrawPictures,
      [ICON_CALCULATOR] = DrawCalculator,
      [ICON_SETTINGS] = DrawSettings,
      [ICON_POWER] = DrawPower,
      [ICON_TETRIS] = DrawTetris,
      [ICON_SNAKE] = DrawSnake,
      [ICON_LIFE] = DrawLife,
      [ICON_BASIC] = DrawBasic,
      [ICON_GUESS] = DrawGuess,
      [ICON_GRADIENT] = DrawGradient,
      [ICON_FOLDER] = DrawFolder,
      [ICON_DOCUMENT] = DrawDocument,
      [ICON_PICTURE] = DrawPicture,
      [ICON_PROGRAM] = DrawProgram,
  };

  if (!RECT_IsEmpty(RECT_Intersect(GFX_GetClip(), (Rect){x, y, ICON_SIZE, ICON_SIZE})))
  {
    functions[icon](x, y);
  }
}

// ---- Symbols ----

// Lines from one point to the next; 0xFF starts another one. The points go from 0 to 32.
#define NEXT 0xFF
#define END 0xFE
#define MAX_POINTS 40
#define SYMBOL_THICKNESS 25 // 1.5 pixels

static const uint8_t g_SymbolLines[][MAX_POINTS] = {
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
    [SYMBOL_MAXIMIZE] = {17, 7, 25, 7, 25, 15, NEXT, 15, 25, 7, 25, 7, 17, NEXT, 24, 8, 18, 14, NEXT, 8, 24, 14, 18, END},
    [SYMBOL_MINIMIZE] = {8, 12, 16, 20, 24, 12, END},
    [SYMBOL_LEFT] = {19, 8, 11, 16, 19, 24, END},
    [SYMBOL_RIGHT] = {13, 8, 21, 16, 13, 24, END},
    [SYMBOL_BACKSPACE] = {27, 16, 5, 16, NEXT, 13, 8, 5, 16, 13, 24, END},
    [SYMBOL_SUN] = {16, 1, 16, 4, NEXT, 16, 28, 16, 31, NEXT, 1, 16, 4, 16, NEXT, 28, 16, 31, 16, NEXT, 5, 5, 7, 7, NEXT, 25, 25, 27, 27, NEXT, 5, 27, 7, 25, END},
    [SYMBOL_MOON] = {18, 4, 13, 8, 12, 14, 15, 19, 21, 21, 27, 19, 25, 24, 20, 28, 13, 28, 7, 24, 4, 18, 5, 11, 10, 6, 18, 4, END},
    [SYMBOL_ACTIVITY] = {3, 17, 9, 17, 13, 6, 19, 27, 23, 17, 29, 17, END},
};

void SYMBOL_Draw(SymbolId symbol, int x, int y, uint32_t color)
{
  const uint8_t *point = g_SymbolLines[symbol];
  int previousX = -1, previousY = 0;

  if (RECT_IsEmpty(RECT_Intersect(GFX_GetClip(), RECT_Grow((Rect){x, y, SYMBOL_SIZE, SYMBOL_SIZE}, 2))))
  {
    return;
  }

  while (*point != END)
  {
    if (*point == NEXT)
    {
      previousX = -1;
      point++;
      continue;
    }
    int pointX = x * SUB + point[0] * SUB / 2 - SUB / 2;
    int pointY = y * SUB + point[1] * SUB / 2 - SUB / 2;
    if (previousX >= 0)
    {
      GFX_DrawStroke(previousX, previousY, pointX, pointY, SYMBOL_THICKNESS, color);
    }
    previousX = pointX;
    previousY = pointY;
    point += 2;
  }

  if (symbol == SYMBOL_SUN)
  {
    GFX_DrawRing(x * SUB + 8 * SUB - SUB / 2, y * SUB + 8 * SUB - SUB / 2, 4 * SUB, SYMBOL_THICKNESS, color);
  }
}
