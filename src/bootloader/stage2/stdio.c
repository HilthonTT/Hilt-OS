#include "stdio.h"
#include "x86.h"
#include <core/format.h>
#include <core/memory.h>
#include <stdarg.h>
#include <stdint.h>

#define SCREEN_WIDTH 80
#define SCREEN_HEIGHT 25
#define BLANK_CELL 0x0720 // a space, light gray on black

#define VGA_INDEX_PORT 0x3D4
#define VGA_DATA_PORT 0x3D5
#define VGA_CURSOR_HIGH 0x0E
#define VGA_CURSOR_LOW 0x0F

static uint16_t *const g_ScreenBuffer = (uint16_t *)0xB8000;
static int g_ScreenX = 0, g_ScreenY = 0;

static void setcursor(int x, int y)
{
  int pos = y * SCREEN_WIDTH + x;

  x86_outb(VGA_INDEX_PORT, VGA_CURSOR_LOW);
  x86_outb(VGA_DATA_PORT, (uint8_t)(pos & 0xFF));
  x86_outb(VGA_INDEX_PORT, VGA_CURSOR_HIGH);
  x86_outb(VGA_DATA_PORT, (uint8_t)((pos >> 8) & 0xFF));
}

static void clearline(int y)
{
  for (int x = 0; x < SCREEN_WIDTH; x++)
  {
    g_ScreenBuffer[y * SCREEN_WIDTH + x] = BLANK_CELL;
  }
}

static void scroll(void)
{
  memmove(g_ScreenBuffer, g_ScreenBuffer + SCREEN_WIDTH,
          (SCREEN_HEIGHT - 1) * SCREEN_WIDTH * sizeof(uint16_t));
  clearline(SCREEN_HEIGHT - 1);
  g_ScreenY--;
}

void clrscr(void)
{
  for (int y = 0; y < SCREEN_HEIGHT; y++)
  {
    clearline(y);
  }

  g_ScreenX = 0;
  g_ScreenY = 0;
  setcursor(g_ScreenX, g_ScreenY);
}

void putc(char c)
{
  if (c == '\n')
  {
    g_ScreenX = 0;
    g_ScreenY++;
  }
  else
  {
    g_ScreenBuffer[g_ScreenY * SCREEN_WIDTH + g_ScreenX] = (BLANK_CELL & 0xFF00) | (uint8_t)c;
    g_ScreenX++;
  }

  if (g_ScreenX >= SCREEN_WIDTH)
  {
    g_ScreenX = 0;
    g_ScreenY++;
  }
  if (g_ScreenY >= SCREEN_HEIGHT)
  {
    scroll();
  }

  setcursor(g_ScreenX, g_ScreenY);
}

static void printf_output(char c, void *context)
{
  (void)context;
  putc(c);
}

void printf(const char *fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  FormatV(printf_output, 0, fmt, args);
  va_end(args);
}
