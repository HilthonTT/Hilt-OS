#include "vga_text.h"
#include "theme.h"
#include <arch/i686/io.h>

#define SCREEN_WIDTH 80
#define SCREEN_HEIGHT 25

#define VGA_INDEX_PORT 0x3D4
#define VGA_DATA_PORT 0x3D5
#define VGA_PALETTE_INDEX_PORT 0x3C8
#define VGA_PALETTE_DATA_PORT 0x3C9
#define VGA_CURSOR_HIGH 0x0E
#define VGA_CURSOR_LOW 0x0F

static volatile uint16_t *const g_ScreenBuffer = (volatile uint16_t *)0xB8000;

static void VGATEXT_DrawCell(int x, int y, char c, uint8_t color)
{
  g_ScreenBuffer[y * SCREEN_WIDTH + x] = (uint8_t)c | (color << 8);
}

static void VGATEXT_DrawCursor(int x, int y)
{
  int pos = y * SCREEN_WIDTH + x;

  i686_outb(VGA_INDEX_PORT, VGA_CURSOR_LOW);
  i686_outb(VGA_DATA_PORT, pos & 0xFF);
  i686_outb(VGA_INDEX_PORT, VGA_CURSOR_HIGH);
  i686_outb(VGA_DATA_PORT, (pos >> 8) & 0xFF);
}

static void VGATEXT_HideCursor(void)
{
  VGATEXT_DrawCursor(0, SCREEN_HEIGHT); // outside of the screen
}

static const ConsoleDriver g_Driver = {
    .Name = "VGA text mode",
    .Width = SCREEN_WIDTH,
    .Height = SCREEN_HEIGHT,
    .DrawCell = VGATEXT_DrawCell,
    .DrawCursor = VGATEXT_DrawCursor,
    .HideCursor = VGATEXT_HideCursor,
};

// The palette has 256 colors; this is where the 16 colors of the text mode are
static uint8_t GetPaletteIndex(int color)
{
  if (color == 6)
  {
    return 0x14;
  }
  return (color < 8) ? color : 0x38 + color - 8;
}

void VGATEXT_Initialize(void)
{
  for (int i = 0; i < COLOR_COUNT; i++)
  {
    // the components have only 6 bits
    i686_outb(VGA_PALETTE_INDEX_PORT, GetPaletteIndex(i));
    i686_outb(VGA_PALETTE_DATA_PORT, (g_Theme[i] >> 18) & 0x3F);
    i686_outb(VGA_PALETTE_DATA_PORT, (g_Theme[i] >> 10) & 0x3F);
    i686_outb(VGA_PALETTE_DATA_PORT, (g_Theme[i] >> 2) & 0x3F);
  }
}

const ConsoleDriver *VGATEXT_GetDriver(void)
{
  return &g_Driver;
}
