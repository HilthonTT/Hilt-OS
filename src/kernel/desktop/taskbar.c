#include "apps/apps.h"
#include "icons.h"
#include "manager.h"
#include "program.h"
#include <core/arrays.h>
#include <core/minmax.h>
#include <drivers/rtc.h>
#include <stddef.h>
#include <stdio.h>

// The bar at the bottom: workspaces, applications and the clock

#define ICON_SIZE_SMALL 30
#define ITEM_SIZE 40
#define ITEM_GAP 4
#define WORKSPACE_WIDTH 30
#define WORKSPACE_HEIGHT 28
#define WORKSPACE_X 12
#define CLOCK_WIDTH 104
#define TOOLTIP_HEIGHT 30
#define TOOLTIP_SPACE 44 // over the bar

static const struct
{
  const char *Label;
  IconId Icon;
  Window *Window; // NULL if it is a program
  const char *Program;
} g_Items[] = {
    {"Start", ICON_LAUNCHER, &g_LauncherWindow, NULL},
    {"Terminal", ICON_TERMINAL, &g_TerminalWindow, NULL},
    {"Files", ICON_FILES, &g_FilesWindow, NULL},
    {"Notes", ICON_NOTES, NULL, NOTES_PATH},
    {"Pictures", ICON_PICTURES, &g_PicturesWindow, NULL},
    {"Paint", ICON_PAINT, &g_PaintWindow, NULL},
    {"Monitor", ICON_MONITOR, &g_MonitorWindow, NULL},
    {"Calculator", ICON_CALCULATOR, NULL, CALCULATOR_PATH},
    {"Settings", ICON_SETTINGS, &g_SettingsWindow, NULL},
};

static int g_Hovered = -1;
static bool g_HasTooltip = false; // until something is clicked
static DateTime g_Time;

static Rect GetBar(void)
{
  Rect screen = DESKTOP_GetScreen();
  return (Rect){0, screen.Height - TASKBAR_HEIGHT, screen.Width, TASKBAR_HEIGHT};
}

static Rect GetItem(int index)
{
  Rect bar = GetBar();
  int width = SIZE(g_Items) * (ITEM_SIZE + ITEM_GAP) - ITEM_GAP;
  return (Rect){(bar.Width - width) / 2 + index * (ITEM_SIZE + ITEM_GAP), bar.Y + (TASKBAR_HEIGHT - ITEM_SIZE) / 2, ITEM_SIZE, ITEM_SIZE};
}

static Rect GetWorkspaceButton(int index)
{
  return (Rect){WORKSPACE_X + index * WORKSPACE_WIDTH, GetBar().Y + (TASKBAR_HEIGHT - WORKSPACE_HEIGHT) / 2, WORKSPACE_WIDTH, WORKSPACE_HEIGHT};
}

static Rect GetClock(void)
{
  Rect bar = GetBar();
  return (Rect){bar.Width - CLOCK_WIDTH, bar.Y, CLOCK_WIDTH, TASKBAR_HEIGHT};
}

static Window *GetWindow(int index) // NULL if the program isn't running
{
  return (g_Items[index].Program != NULL) ? PROGRAM_FindWindow(g_Items[index].Program) : g_Items[index].Window;
}

static int FindItem(int x, int y)
{
  for (size_t i = 0; i < SIZE(g_Items); i++)
  {
    if (RECT_Contains(RECT_Grow(GetItem(i), ITEM_GAP / 2), x, y))
    {
      return i;
    }
  }
  return -1;
}

void TASKBAR_Invalidate(void)
{
  Rect bar = GetBar();
  DESKTOP_Invalidate((Rect){bar.X, bar.Y - TOOLTIP_SPACE, bar.Width, bar.Height + TOOLTIP_SPACE});
}

// ---- Drawing ----

static void DrawItem(int index)
{
  Rect item = GetItem(index);
  const Window *window = GetWindow(index);
  bool isOpen = window != NULL && window->IsOpen;
  bool isFocused = isOpen && WINDOW_IsFocused(window);

  if (isFocused || index == g_Hovered)
  {
    GFX_FillRounded(item, CONTROL_RADIUS, isFocused ? UI_CARD_ACTIVE : UI_CARD);
    GFX_DrawOutline(item, CORNERS_All(CONTROL_RADIUS), UI_LINE);
  }
  ICON_DrawScaled(g_Items[index].Icon, item.X + (ITEM_SIZE - ICON_SIZE_SMALL) / 2, item.Y + 4, ICON_SIZE_SMALL);
  if (isOpen && window->Popup == POPUP_NONE)
  {
    int width = isFocused ? 16 : 6;
    GFX_FillRounded((Rect){item.X + (ITEM_SIZE - width) / 2, item.Y + ITEM_SIZE - 4, width, 3}, 1, isFocused ? UI_ACCENT : UI_MUTED);
  }
}

static void DrawTooltip(int index)
{
  Rect item = GetItem(index);
  int width = FONT_GetTextWidth(FONT_SMALL, g_Items[index].Label) + 24;
  Rect tooltip = {item.X + (ITEM_SIZE - width) / 2, GetBar().Y - TOOLTIP_HEIGHT - 8, width, TOOLTIP_HEIGHT};
  GFX_FillRounded(tooltip, CONTROL_RADIUS, UI_PLATE);
  GFX_DrawOutline(tooltip, CORNERS_All(CONTROL_RADIUS), UI_LINE);
  GFX_DrawTextCentered(tooltip, FONT_SMALL, UI_STRONG, g_Items[index].Label);
}

static void DrawWorkspaces(void)
{
  for (int i = 0; i < WORKSPACE_COUNT; i++)
  {
    Rect button = GetWorkspaceButton(i);
    bool isCurrent = i == WINDOWS_GetWorkspace();
    char text[2] = {'1' + i, '\0'};

    button.Width -= 4;
    if (isCurrent)
    {
      GFX_FillRounded(button, CONTROL_RADIUS, UI_ACCENT);
    }
    GFX_DrawTextCentered(button, isCurrent ? FONT_BOLD : FONT_NORMAL,
                         isCurrent ? UI_ON_ACCENT : WINDOWS_IsWorkspaceUsed(i) ? UI_STRONG : UI_MUTED, text);
    if (!isCurrent && WINDOWS_IsWorkspaceUsed(i))
    {
      GFX_FillCircle(button.X + button.Width / 2, button.Y + button.Height, 2, UI_MUTED);
    }
  }
}

static void DrawClock(void)
{
  Rect clock = GetClock();
  int right = clock.X + clock.Width - 16;
  char text[32];

  snprintf(text, sizeof(text), "%02u:%02u", g_Time.Hour, g_Time.Minute);
  GFX_DrawTextRight(right, clock.Y + 7, FONT_SMALL, UI_STRONG, text);
  snprintf(text, sizeof(text), "%02u/%02u/%04u", g_Time.Day, g_Time.Month, g_Time.Year);
  GFX_DrawTextRight(right, clock.Y + 25, FONT_SMALL, UI_TEXT, text);
}

void TASKBAR_Draw(Rect dirty)
{
  Rect bar = GetBar();
  if (dirty.Y + dirty.Height < bar.Y - TOOLTIP_SPACE)
  {
    return;
  }

  GFX_DrawGlass(bar, CORNERS_All(0), UI_GLASS, UI_GLASS);
  GFX_FillRect((Rect){bar.X, bar.Y, bar.Width, 1}, UI_LINE);
  DrawWorkspaces();
  for (size_t i = 0; i < SIZE(g_Items); i++)
  {
    DrawItem(i);
  }
  DrawClock();

  if (g_Hovered >= 0 && g_HasTooltip)
  {
    DrawTooltip(g_Hovered);
  }
}

// ---- Events ----

void TASKBAR_Tick(void)
{
  DateTime now = RTC_GetDateTime();
  if (now.Minute != g_Time.Minute || now.Hour != g_Time.Hour || now.Day != g_Time.Day)
  {
    g_Time = now;
    DESKTOP_Invalidate(GetClock());
  }
}

static void ToggleWindow(Window *window)
{
  if (!WINDOW_IsFocused(window))
  {
    WINDOW_Open(window);
  }
  else if (window->Popup != POPUP_NONE)
  {
    WINDOW_Close(window);
  }
  else
  {
    WINDOWS_Minimize(window);
  }
}

bool TASKBAR_Press(int x, int y)
{
  if (!RECT_Contains(GetBar(), x, y))
  {
    return false;
  }

  g_HasTooltip = false;
  TASKBAR_Invalidate();
  int item = FindItem(x, y);
  Window *focused = WINDOWS_GetFocused();
  if (item >= 0)
  {
    Window *window = GetWindow(item);
    if (window != NULL)
    {
      ToggleWindow(window);
    }
    else
    {
      PROGRAM_Launch(g_Items[item].Program, NULL);
    }
    return true;
  }
  if (RECT_Contains(GetClock(), x, y))
  {
    ToggleWindow(&g_TodayWindow);
    return true;
  }

  if (focused != NULL && focused->Popup != POPUP_NONE)
  {
    WINDOW_Close(focused);
  }
  for (int i = 0; i < WORKSPACE_COUNT; i++)
  {
    if (RECT_Contains(GetWorkspaceButton(i), x, y))
    {
      WINDOWS_SetWorkspace(i);
    }
  }
  return true;
}

void TASKBAR_MoveMouse(int x, int y)
{
  int hovered = FindItem(x, y);
  if (hovered != g_Hovered)
  {
    g_Hovered = hovered;
    g_HasTooltip = true;
    TASKBAR_Invalidate();
  }
}
