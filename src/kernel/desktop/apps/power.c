#include "../desktop.h"
#include "../controls.h"
#include "apps.h"
#include <drivers/keyboard.h>
#include <hal/hal.h>
#include <stddef.h>

#define WIDTH 340
#define HEIGHT 128
#define PADDING 20
#define BUTTON_WIDTH ((WIDTH - 2 * PADDING - 12) / 2)

static const char *g_Message = "What do you want to do?";

static void Draw(Window *window, Rect content);
static void OnClick(Window *window, int x, int y);
static void OnKey(Window *window, int key);

Window g_PowerWindow = {
    .Title = "Power",
    .Frame = {0, 0, WIDTH, HEIGHT},
    .Popup = POPUP_CENTER,
    .Draw = Draw,
    .OnClick = OnClick,
    .OnKey = OnKey,
};

static Rect GetButton(int index)
{
  return (Rect){PADDING + index * (BUTTON_WIDTH + 12), 66, BUTTON_WIDTH, 42};
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  static const char *const labels[] = {"Restart", "Shut down"};

  GFX_DrawTextCentered((Rect){content.X, content.Y + 22, WIDTH, 24}, FONT_NORMAL, UI_TEXT, g_Message);
  for (int i = 0; i < 2; i++)
  {
    CONTROL_DrawButton(CONTROL_Place(content, GetButton(i)), (i == 0) ? BUTTON_NORMAL : BUTTON_DANGER, labels[i]);
  }
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  if (RECT_Contains(GetButton(0), x, y))
  {
    DESKTOP_PrepareShutdown();
    HAL_Reboot();
  }
  if (RECT_Contains(GetButton(1), x, y))
  {
    DESKTOP_PrepareShutdown();
    HAL_PowerOff();
    g_Message = "You can turn off the computer now.";
    WINDOW_Invalidate(&g_PowerWindow);
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  if (key == KEY_ESCAPE)
  {
    WINDOW_Close(&g_PowerWindow);
  }
}
