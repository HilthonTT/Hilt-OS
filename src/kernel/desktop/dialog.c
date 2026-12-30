#include "dialog.h"
#include "controls.h"
#include "manager.h"
#include <drivers/keyboard.h>
#include <stdio.h>

#define WIDTH 400
#define HEIGHT 158
#define PADDING 22
#define BUTTON_WIDTH 110
#define BUTTON_HEIGHT 36

static char g_Title[48], g_Text[80], g_Button[16];
static void (*g_OnAccept)(void);

static void Draw(Window *window, Rect content);
static void OnClick(Window *window, int x, int y);
static void OnKey(Window *window, int key);

Window g_DialogWindow = {
    .Title = "Question",
    .Frame = {0, 0, WIDTH, HEIGHT},
    .Popup = POPUP_FREE,
    .Draw = Draw,
    .OnClick = OnClick,
    .OnKey = OnKey,
};

void DIALOG_Confirm(const char *title, const char *text, const char *button, void (*onAccept)(void))
{
  Rect screen = DESKTOP_GetScreen();
  snprintf(g_Title, sizeof(g_Title), "%s", title);
  snprintf(g_Text, sizeof(g_Text), "%s", text);
  snprintf(g_Button, sizeof(g_Button), "%s", button);
  g_OnAccept = onAccept;

  g_DialogWindow.Frame.X = (screen.Width - WIDTH) / 2;
  g_DialogWindow.Frame.Y = (screen.Height - TASKBAR_HEIGHT - HEIGHT) / 2;
  WINDOW_Open(&g_DialogWindow);
}

// 0 cancels, 1 accepts
static Rect GetButton(int index)
{
  return (Rect){WIDTH - PADDING - BUTTON_WIDTH - (1 - index) * (BUTTON_WIDTH + 10), HEIGHT - PADDING - BUTTON_HEIGHT,
                BUTTON_WIDTH, BUTTON_HEIGHT};
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  GFX_DrawTextLimited(content.X + PADDING, content.Y + 20, WIDTH - 2 * PADDING, FONT_BOLD, UI_STRONG, g_Title);
  GFX_DrawTextLimited(content.X + PADDING, content.Y + 48, WIDTH - 2 * PADDING, FONT_NORMAL, UI_TEXT, g_Text);
  CONTROL_DrawButton(CONTROL_Place(content, GetButton(0)), BUTTON_NORMAL, "Cancel");
  CONTROL_DrawButton(CONTROL_Place(content, GetButton(1)), BUTTON_DANGER, g_Button);
}

static void Finish(bool isAccepted)
{
  WINDOW_Close(&g_DialogWindow);
  if (isAccepted)
  {
    g_OnAccept();
  }
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  for (int i = 0; i < 2; i++)
  {
    if (RECT_Contains(GetButton(i), x, y))
    {
      Finish(i == 1);
      return;
    }
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  if (key == '\n' || key == KEY_ESCAPE)
  {
    Finish(key == '\n');
  }
}
