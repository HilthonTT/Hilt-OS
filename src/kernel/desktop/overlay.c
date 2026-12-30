#include "desktop.h"
#include "icons.h"
#include "manager.h"
#include <core/minmax.h>
#include <drivers/pit.h>
#include <stddef.h>
#include <stdio.h>

// ---- Notifications ----

#define MAX_NOTIFICATIONS 3
#define NOTIFICATION_WIDTH 330
#define NOTIFICATION_HEIGHT 66
#define NOTIFICATION_GAP 10
#define NOTIFICATION_TIME 5000 // milliseconds
#define NOTIFICATION_MARGIN 16
#define SHADOW_SIZE 20

typedef struct
{
  char Title[40], Text[80];
  uint64_t End;
} Notification;

static Notification g_Notifications[MAX_NOTIFICATIONS]; // the first one is the newest
static int g_NotificationCount = 0;

static Rect GetNotification(int index)
{
  Rect screen = DESKTOP_GetScreen();
  return (Rect){screen.Width - NOTIFICATION_WIDTH - NOTIFICATION_MARGIN,
                screen.Height - TASKBAR_HEIGHT - NOTIFICATION_MARGIN - NOTIFICATION_HEIGHT - index * (NOTIFICATION_HEIGHT + NOTIFICATION_GAP),
                NOTIFICATION_WIDTH, NOTIFICATION_HEIGHT};
}

static void InvalidateNotifications(void)
{
  for (int i = 0; i < MAX_NOTIFICATIONS; i++)
  {
    DESKTOP_Invalidate(RECT_Grow(GetNotification(i), SHADOW_SIZE));
  }
}

void DESKTOP_Notify(const char *title, const char *text)
{
  if (!DESKTOP_IsRunning())
  {
    return;
  }
  g_NotificationCount = min(g_NotificationCount + 1, MAX_NOTIFICATIONS);
  for (int i = g_NotificationCount - 1; i > 0; i--)
  {
    g_Notifications[i] = g_Notifications[i - 1];
  }

  Notification *notification = &g_Notifications[0];
  snprintf(notification->Title, sizeof(notification->Title), "%s", title);
  snprintf(notification->Text, sizeof(notification->Text), "%s", text);
  notification->End = PIT_GetMilliseconds() + NOTIFICATION_TIME;
  InvalidateNotifications();
}

static void DrawNotifications(void)
{
  for (int i = 0; i < g_NotificationCount; i++)
  {
    Rect rect = GetNotification(i);
    GFX_DrawShadow(rect, WINDOW_RADIUS, SHADOW_SIZE, UI_SHADOW);
    GFX_DrawGlass(rect, CORNERS_All(WINDOW_RADIUS), UI_GLASS_INACTIVE, UI_GLASS_INACTIVE);
    GFX_DrawOutline(rect, CORNERS_All(WINDOW_RADIUS), UI_LINE);
    SYMBOL_DrawScaled(SYMBOL_LOGO, rect.X + 18, rect.Y + 21, 24, UI_STRONG);
    GFX_DrawTextLimited(rect.X + 58, rect.Y + 14, rect.Width - 74, FONT_BOLD, UI_STRONG, g_Notifications[i].Title);
    GFX_DrawTextLimited(rect.X + 58, rect.Y + 36, rect.Width - 74, FONT_SMALL, UI_MUTED, g_Notifications[i].Text);
  }
}

void OVERLAY_Tick(void)
{
  // the oldest one is the last
  if (g_NotificationCount > 0 && PIT_GetMilliseconds() >= g_Notifications[g_NotificationCount - 1].End)
  {
    InvalidateNotifications();
    g_NotificationCount--;
  }
}

// ---- Alt+Tab ----

#define SWITCHER_WIDTH 420
#define SWITCHER_PADDING 10
#define SWITCHER_ROW 42
#define SWITCHER_MAX 12

static bool g_IsSwitching = false;
static int g_Selected;

static int GetWindowCount(void)
{
  int count = 0;
  while (count < SWITCHER_MAX && WINDOWS_GetOpen(count) != NULL)
  {
    count++;
  }
  return count;
}

static Rect GetSwitcher(void)
{
  Rect screen = DESKTOP_GetScreen();
  int height = SWITCHER_MAX * SWITCHER_ROW + 2 * SWITCHER_PADDING;
  int used = GetWindowCount() * SWITCHER_ROW + 2 * SWITCHER_PADDING;
  return (Rect){(screen.Width - SWITCHER_WIDTH) / 2, (screen.Height - height) / 2 + (height - used) / 2, SWITCHER_WIDTH, used};
}

static void InvalidateSwitcher(void)
{
  DESKTOP_Invalidate(RECT_Grow(GetSwitcher(), SHADOW_SIZE));
}

void SWITCHER_Next(void)
{
  int count = GetWindowCount();
  if (count == 0)
  {
    return;
  }
  if (!g_IsSwitching)
  {
    // the first one is already in front, if it is visible
    g_IsSwitching = true;
    g_Selected = WINDOW_IsFocused(WINDOWS_GetOpen(0)) ? 0 : -1;
  }
  g_Selected = (g_Selected + 1) % count;
  InvalidateSwitcher();
}

void SWITCHER_Cancel(void)
{
  if (g_IsSwitching)
  {
    InvalidateSwitcher();
    g_IsSwitching = false;
  }
}

void SWITCHER_Accept(void)
{
  if (g_IsSwitching)
  {
    Window *window = WINDOWS_GetOpen(g_Selected);
    SWITCHER_Cancel();
    if (window != NULL)
    {
      WINDOW_Open(window);
    }
  }
}

static void DrawSwitcher(void)
{
  Rect rect = GetSwitcher();
  GFX_DrawShadow(rect, WINDOW_RADIUS, SHADOW_SIZE, UI_SHADOW);
  GFX_DrawGlass(rect, CORNERS_All(WINDOW_RADIUS), UI_GLASS_INACTIVE, UI_GLASS_INACTIVE);
  GFX_DrawOutline(rect, CORNERS_All(WINDOW_RADIUS), UI_LINE);

  for (int i = 0; i < GetWindowCount(); i++)
  {
    const Window *window = WINDOWS_GetOpen(i);
    Rect row = {rect.X + SWITCHER_PADDING, rect.Y + SWITCHER_PADDING + i * SWITCHER_ROW, rect.Width - 2 * SWITCHER_PADDING, SWITCHER_ROW};
    int y = row.Y + (SWITCHER_ROW - FONT_GetLineHeight(FONT_NORMAL)) / 2;
    char text[32];

    if (i == g_Selected)
    {
      GFX_FillRounded(RECT_Grow(row, -2), CONTROL_RADIUS, UI_ACCENT);
    }
    snprintf(text, sizeof(text), "%sWorkspace %d", window->IsMinimized ? "Minimized   " : "", window->Workspace + 1);
    GFX_DrawTextLimited(row.X + 16, y, row.Width - 190, FONT_BOLD, (i == g_Selected) ? UI_ON_ACCENT : UI_STRONG, window->Title);
    GFX_DrawTextRight(row.X + row.Width - 16, y + 1, FONT_SMALL, (i == g_Selected) ? UI_ON_ACCENT : UI_MUTED, text);
  }
}

void OVERLAY_Draw(Rect dirty)
{
  (void)dirty;
  DrawNotifications();
  if (g_IsSwitching)
  {
    DrawSwitcher();
  }
}
