#include "../icons.h"
#include "../program.h"
#include "apps.h"
#include <core/arrays.h>
#include <drivers/keyboard.h>
#include <stddef.h>

// All the applications and programs. It opens over the dock.

#define COLUMNS 6
#define ROWS 2
#define ITEM_WIDTH 96
#define ITEM_HEIGHT 94
#define PADDING 16
#define WIDTH (COLUMNS * ITEM_WIDTH + 2 * PADDING)
#define HEIGHT (ROWS * ITEM_HEIGHT + 2 * PADDING)

static const struct
{
  const char *Label;
  IconId Icon;
  Window *Window;      // only one of these isn't NULL
  const char *Program; // it has its own window
  const char *Command; // for the terminal
} g_Items[COLUMNS * ROWS] = {
    {"Terminal", ICON_TERMINAL, &g_TerminalWindow, NULL, NULL},
    {"Files", ICON_FILES, &g_FilesWindow, NULL, NULL},
    {"Notes", ICON_NOTES, NULL, NOTES_PATH, NULL},
    {"Pictures", ICON_PICTURES, &g_PicturesWindow, NULL, NULL},
    {"Calculator", ICON_CALCULATOR, NULL, CALCULATOR_PATH, NULL},
    {"Settings", ICON_SETTINGS, &g_SettingsWindow, NULL, NULL},
    {"Tetris", ICON_TETRIS, NULL, TETRIS_PATH, NULL},
    {"Snake", ICON_SNAKE, NULL, NULL, "snake"},
    {"Life", ICON_LIFE, NULL, NULL, "life"},
    {"BASIC", ICON_BASIC, NULL, NULL, "basic"},
    {"Guess", ICON_GUESS, NULL, NULL, "basic /basic/guess.bas"},
    {"Gradient", ICON_GRADIENT, NULL, NULL, "gradient"},
};

static void Draw(Window *window, Rect content);
static void OnClick(Window *window, int x, int y);
static void OnKey(Window *window, int key);

Window g_LauncherWindow = {
    .Title = "Programs",
    .Frame = {0, 0, WIDTH, HEIGHT},
    .IsPopup = true,
    .Draw = Draw,
    .OnClick = OnClick,
    .OnKey = OnKey,
};

static Rect GetItem(int index)
{
  return (Rect){PADDING + index % COLUMNS * ITEM_WIDTH, PADDING + index / COLUMNS * ITEM_HEIGHT, ITEM_WIDTH, ITEM_HEIGHT};
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  for (size_t i = 0; i < SIZE(g_Items); i++)
  {
    Rect item = GetItem(i);
    item.X += content.X;
    item.Y += content.Y;
    ICON_Draw(g_Items[i].Icon, item.X + (ITEM_WIDTH - ICON_SIZE) / 2, item.Y + 10);
    GFX_DrawTextCentered((Rect){item.X, item.Y + 64, ITEM_WIDTH, 18}, FONT_SMALL, UI_TEXT, g_Items[i].Label);
  }
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  for (size_t i = 0; i < SIZE(g_Items); i++)
  {
    if (!RECT_Contains(GetItem(i), x, y))
    {
      continue;
    }
    if (g_Items[i].Window != NULL)
    {
      WINDOW_Open(g_Items[i].Window); // which closes this one
    }
    else if (g_Items[i].Program != NULL)
    {
      WINDOW_Close(&g_LauncherWindow);
      PROGRAM_Launch(g_Items[i].Program, NULL);
    }
    else
    {
      TERMINAL_RunCommand(g_Items[i].Command);
    }
    return;
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  if (key == KEY_ESCAPE)
  {
    WINDOW_Close(&g_LauncherWindow);
  }
}
