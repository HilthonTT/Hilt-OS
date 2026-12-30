#include "gradient.h"
#include <desktop/desktop.h>
#include <drivers/console/console.h>
#include <drivers/console/framebuffer.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <stddef.h>

#define FRAME_TIME 20 // milliseconds
#define SPEED 3       // pixels per frame
#define COLOR_LEVELS 256

// The gradient goes through these colors, 0xRRGGBB
static const uint32_t g_Stops[] = {0x15161A, 0x5B2A6B, 0xD9447A, 0xFF8A45, 0xFFE9C9};
#define SEGMENTS (sizeof(g_Stops) / sizeof(g_Stops[0]) - 1)

static uint8_t Interpolate(uint8_t from, uint8_t to, uint32_t position, uint32_t length)
{
  return (from * (length - position) + to * position) / length;
}

static void InitializeColors(uint32_t colors[COLOR_LEVELS])
{
  uint32_t length = COLOR_LEVELS / SEGMENTS;

  for (uint32_t i = 0; i < COLOR_LEVELS; i++)
  {
    uint32_t from = g_Stops[i / length];
    uint32_t to = g_Stops[i / length + 1];
    uint32_t position = i % length;

    colors[i] = FRAMEBUFFER_MapColor(Interpolate(from >> 16, to >> 16, position, length),
                                     Interpolate(from >> 8, to >> 8, position, length),
                                     Interpolate(from, to, position, length));
  }
}

// Smooth wave between 0 and 255, which repeats every 1024 pixels
static uint32_t GetWave(uint32_t position)
{
  int32_t x = position % 1024;
  if (x >= 512)
  {
    x = 1023 - x;
  }
  // 3x^2 - 2x^3, a smooth step from 0 to 1
  return (uint32_t)(x * x / 512 * (3 * 512 - 2 * x) / 512) * 255 / 512;
}

bool GRADIENT_Run(void)
{
  const FramebufferInfo *screen = FRAMEBUFFER_GetInfo();
  if (screen == NULL)
  {
    return false;
  }

  DESKTOP_SetPaused(true);

  uint32_t colors[COLOR_LEVELS];
  InitializeColors(colors);

  uint32_t waves[1024];
  for (uint32_t i = 0; i < 1024; i++)
  {
    waves[i] = GetWave(i);
  }

  for (uint32_t offset = 0; KEYBOARD_TryReadKey() == KEY_NONE; offset += SPEED)
  {
    for (uint32_t y = 0; y < screen->Height; y++)
    {
      volatile uint32_t *pixels = FRAMEBUFFER_GetLine(y);
      uint32_t shift = waves[(y + offset) % 1024];

      for (uint32_t x = 0; x < screen->Width; x++)
      {
        uint32_t level = waves[(x + shift + offset) % 1024] + waves[(y + x / 2 - offset) % 1024];
        pixels[x] = colors[level / 2];
      }
    }
    PIT_Sleep(FRAME_TIME);
  }

  CONSOLE_Redraw();
  DESKTOP_SetPaused(false);
  return true;
}
