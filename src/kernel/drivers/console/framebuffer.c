#include "framebuffer.h"
#include "theme.h"
#include <core/memory.h>
#include <core/minmax.h>
#include <stddef.h>

#define GLYPH_WIDTH 8
#define GLYPH_HEIGHT 16
#define GLYPH_COUNT 256
#define CURSOR_HEIGHT 2

// There is some space between the lines, and around the edges of the screen
#define CELL_WIDTH GLYPH_WIDTH
#define CELL_HEIGHT 18
#define GLYPH_TOP ((CELL_HEIGHT - GLYPH_HEIGHT) / 2)
#define MIN_MARGIN_X 16
#define MIN_MARGIN_Y 4

static FramebufferInfo g_Info;
static ConsoleDriver g_Driver;
static uint8_t g_Font[GLYPH_COUNT][GLYPH_HEIGHT];
static int g_MarginX, g_MarginY;
static uint32_t g_Colors[COLOR_COUNT]; // the theme, in the format of the screen

uint32_t FRAMEBUFFER_MapColor(uint8_t red, uint8_t green, uint8_t blue)
{
  return ((uint32_t)red << g_Info.RedPosition) |
         ((uint32_t)green << g_Info.GreenPosition) |
         ((uint32_t)blue << g_Info.BluePosition);
}

volatile uint32_t *FRAMEBUFFER_GetLine(int y)
{
  return (volatile uint32_t *)(g_Info.Address + y * g_Info.Pitch);
}

static void FRAMEBUFFER_FillRectangle(int x, int y, int width, int height, uint32_t color)
{
  for (int line = y; line < y + height; line++)
  {
    volatile uint32_t *pixels = FRAMEBUFFER_GetLine(line);
    for (int column = x; column < x + width; column++)
    {
      pixels[column] = color;
    }
  }
}

// The cells at the edges also draw the margin next to them
static void FRAMEBUFFER_DrawMargin(int x, int y, uint32_t color)
{
  int left = (x == 0) ? 0 : g_MarginX + x * CELL_WIDTH;
  int right = (x == g_Driver.Width - 1) ? (int)g_Info.Width : g_MarginX + (x + 1) * CELL_WIDTH;
  int cellTop = g_MarginY + y * CELL_HEIGHT;

  if (y == 0)
  {
    FRAMEBUFFER_FillRectangle(left, 0, right - left, g_MarginY, color);
  }
  if (y == g_Driver.Height - 1)
  {
    int bottom = cellTop + CELL_HEIGHT;
    FRAMEBUFFER_FillRectangle(left, bottom, right - left, g_Info.Height - bottom, color);
  }
  if (x == 0)
  {
    FRAMEBUFFER_FillRectangle(0, cellTop, g_MarginX, CELL_HEIGHT, color);
  }
  if (x == g_Driver.Width - 1)
  {
    int cellRight = g_MarginX + (x + 1) * CELL_WIDTH;
    FRAMEBUFFER_FillRectangle(cellRight, cellTop, g_Info.Width - cellRight, CELL_HEIGHT, color);
  }
}

static void FRAMEBUFFER_DrawCell(int x, int y, char c, uint8_t color)
{
  const uint8_t *glyph = g_Font[(uint8_t)c];
  uint32_t foreground = g_Colors[color & 0x0F];
  uint32_t background = g_Colors[color >> 4];

  for (int line = 0; line < CELL_HEIGHT; line++)
  {
    volatile uint32_t *pixels = FRAMEBUFFER_GetLine(g_MarginY + y * CELL_HEIGHT + line) + g_MarginX + x * CELL_WIDTH;

    // Repeat the first and last lines of the glyph in the space between the
    // lines. They are empty, except in the characters used to draw boxes, which
    // have to touch each other.
    int glyphLine = min(max(line - GLYPH_TOP, 0), GLYPH_HEIGHT - 1);

    for (int column = 0; column < GLYPH_WIDTH; column++)
    {
      // the leftmost pixel is the most significant bit
      pixels[column] = (glyph[glyphLine] & (0x80 >> column)) ? foreground : background;
    }
  }

  if (x == 0 || y == 0 || x == g_Driver.Width - 1 || y == g_Driver.Height - 1)
  {
    FRAMEBUFFER_DrawMargin(x, y, background);
  }
}

static void FRAMEBUFFER_DrawCursor(int x, int y)
{
  FRAMEBUFFER_FillRectangle(g_MarginX + x * CELL_WIDTH,
                            g_MarginY + (y + 1) * CELL_HEIGHT - CURSOR_HEIGHT,
                            CELL_WIDTH, CURSOR_HEIGHT, g_Colors[COLOR_ACCENT]);
}

static void FRAMEBUFFER_HideCursor(void)
{
  // nothing to do: drawing the cell again was enough
}

void FRAMEBUFFER_Initialize(const FramebufferInfo *info)
{
  g_Info = *info;
  if (g_Info.Address == 0)
  {
    return;
  }

  memcpy(g_Font, (const void *)g_Info.FontAddress, sizeof(g_Font));

  for (size_t i = 0; i < COLOR_COUNT; i++)
  {
    g_Colors[i] = FRAMEBUFFER_MapColor(g_Theme[i] >> 16, g_Theme[i] >> 8, g_Theme[i]);
  }

  int width = (g_Info.Width - 2 * MIN_MARGIN_X) / CELL_WIDTH;
  int height = (g_Info.Height - 2 * MIN_MARGIN_Y) / CELL_HEIGHT;
  g_MarginX = (g_Info.Width - width * CELL_WIDTH) / 2;
  g_MarginY = (g_Info.Height - height * CELL_HEIGHT) / 2;

  g_Driver = (ConsoleDriver){
      .Name = "VBE framebuffer",
      .Width = width,
      .Height = height,
      .HeaderHeight = 1,
      .DrawCell = FRAMEBUFFER_DrawCell,
      .DrawCursor = FRAMEBUFFER_DrawCursor,
      .HideCursor = FRAMEBUFFER_HideCursor,
  };
}

const FramebufferInfo *FRAMEBUFFER_GetInfo(void)
{
  return (g_Info.Address != 0) ? &g_Info : NULL;
}

const ConsoleDriver *FRAMEBUFFER_GetDriver(void)
{
  return (g_Info.Address != 0) ? &g_Driver : NULL;
}

const uint8_t *FRAMEBUFFER_GetGlyph(char c)
{
  return g_Font[(uint8_t)c];
}
