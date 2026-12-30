#include "gradient.h"
#include <drivers/console/console.h>
#include <drivers/console/framebuffer.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <stddef.h>

#define FRAME_TIME 20 // milliseconds
#define SPEED 2       // pixels per frame

bool GRADIENT_Run(void)
{
  const FramebufferInfo *screen = FRAMEBUFFER_GetInfo();
  if (screen == NULL)
  {
    return false;
  }

  for (uint32_t offset = 0; KEYBOARD_TryReadKey() == KEY_NONE; offset += SPEED)
  {
    for (uint32_t y = 0; y < screen->Height; y++)
    {
      volatile uint32_t *pixels = FRAMEBUFFER_GetLine(y);
      for (uint32_t x = 0; x < screen->Width; x++)
      {
        pixels[x] = FRAMEBUFFER_MapColor(x + offset, y + offset, x + y);
      }
    }
    PIT_Sleep(FRAME_TIME);
  }

  CONSOLE_Redraw();
  return true;
}
