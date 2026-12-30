#include "framebuffer.h"
#include <core/arrays.h>
#include <core/memory.h>
#include <stddef.h>

#define GLYPH_WIDTH 8
#define GLYPH_HEIGHT 16
#define GLYPH_COUNT 256
#define CURSOR_HEIGHT 2

// Same colors as the VGA text mode, 0xRRGGBB
static const uint32_t g_Palette[] = {
    [COLOR_BLACK] = 0x000000,
    [COLOR_BLUE] = 0x0000AA,
    [COLOR_GREEN] = 0x00AA00,
    [COLOR_CYAN] = 0x00AAAA,
    [COLOR_RED] = 0xAA0000,
    [COLOR_MAGENTA] = 0xAA00AA,
    [COLOR_BROWN] = 0xAA5500,
    [COLOR_LIGHT_GRAY] = 0xAAAAAA,
    [COLOR_DARK_GRAY] = 0x555555,
    [COLOR_LIGHT_BLUE] = 0x5555FF,
    [COLOR_LIGHT_GREEN] = 0x55FF55,
    [COLOR_LIGHT_CYAN] = 0x55FFFF,
    [COLOR_LIGHT_RED] = 0xFF5555,
    [COLOR_LIGHT_MAGENTA] = 0xFF55FF,
    [COLOR_YELLOW] = 0xFFFF55,
    [COLOR_WHITE] = 0xFFFFFF,
};

static FramebufferInfo g_Info;
static ConsoleDriver g_Driver;
static uint8_t g_Font[GLYPH_COUNT][GLYPH_HEIGHT];
static uint32_t g_Colors[SIZE(g_Palette)]; // the palette, in the format of the screen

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

static void FRAMEBUFFER_DrawCell(int x, int y, char c, uint8_t color)
{
  const uint8_t *glyph = g_Font[(uint8_t)c];
  uint32_t foreground = g_Colors[color & 0x0F];
  uint32_t background = g_Colors[color >> 4];

  for (int line = 0; line < GLYPH_HEIGHT; line++)
  {
    volatile uint32_t *pixels = FRAMEBUFFER_GetLine(y * GLYPH_HEIGHT + line) + x * GLYPH_WIDTH;

    for (int column = 0; column < GLYPH_WIDTH; column++)
    {
      // the leftmost pixel is the most significant bit
      pixels[column] = (glyph[line] & (0x80 >> column)) ? foreground : background;
    }
  }
}

static void FRAMEBUFFER_DrawCursor(int x, int y, uint8_t color)
{
  for (int line = GLYPH_HEIGHT - CURSOR_HEIGHT; line < GLYPH_HEIGHT; line++)
  {
    volatile uint32_t *pixels = FRAMEBUFFER_GetLine(y * GLYPH_HEIGHT + line) + x * GLYPH_WIDTH;

    for (int column = 0; column < GLYPH_WIDTH; column++)
    {
      pixels[column] = g_Colors[color & 0x0F];
    }
  }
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

  for (size_t i = 0; i < SIZE(g_Palette); i++)
  {
    g_Colors[i] = FRAMEBUFFER_MapColor(g_Palette[i] >> 16, g_Palette[i] >> 8, g_Palette[i]);
  }

  g_Driver = (ConsoleDriver){
      .Name = "VBE framebuffer",
      .Width = g_Info.Width / GLYPH_WIDTH,
      .Height = g_Info.Height / GLYPH_HEIGHT,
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
