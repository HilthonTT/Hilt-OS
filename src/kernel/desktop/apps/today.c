#include "../icons.h"
#include "apps.h"
#include <core/minmax.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <drivers/rtc.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <stdio.h>

// Opens over the clock: the time, a calendar and the state of the system

#define WIDTH 320
#define HEIGHT 476
#define PADDING 22
#define CALENDAR_Y 104
#define DAY_WIDTH 39
#define DAY_HEIGHT 32
#define STATUS_Y 368

static const char *const g_Months[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"};
static const char *const g_Days[] = {
    "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};

static int g_Offset = 0; // months after the current one

static void Draw(Window *window, Rect content);
static void OnOpen(Window *window);
static void OnClick(Window *window, int x, int y);
static void OnWheel(Window *window, int amount);
static void OnKey(Window *window, int key);
static void OnTick(Window *window);

Window g_TodayWindow = {
    .Title = "Today",
    .Frame = {0, 0, WIDTH, HEIGHT},
    .Popup = POPUP_CORNER,
    .Draw = Draw,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnWheel = OnWheel,
    .OnKey = OnKey,
    .OnTick = OnTick,
};

static int GetDaysInMonth(int year, int month)
{
  static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  bool isLeap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  return days[month - 1] + (month == 2 && isLeap);
}

// 0 is Monday (Sakamoto's algorithm)
static int GetDayOfWeek(int year, int month, int day)
{
  static const uint8_t offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (month < 3)
  {
    year--;
  }
  return (year + year / 4 - year / 100 + year / 400 + offsets[month - 1] + day + 6) % 7;
}

static DateTime GetTime(void)
{
  DateTime now = RTC_GetDateTime();
  now.Month = max(min(now.Month, 12), 1); // a broken clock must not crash the calendar
  return now;
}

static Rect GetArrow(int index)
{
  return (Rect){WIDTH - PADDING - 60 + index * 30, CALENDAR_Y - 6, 30, 30};
}

static void DrawCalendar(Rect content, DateTime now)
{
  int months = now.Year * 12 + now.Month - 1 + g_Offset;
  int year = months / 12, month = months % 12 + 1;
  int gridX = content.X + (WIDTH - 7 * DAY_WIDTH) / 2;
  int gridY = content.Y + CALENDAR_Y + 34;
  char text[32];

  snprintf(text, sizeof(text), "%s %d", g_Months[month - 1], year);
  GFX_DrawText(content.X + PADDING, content.Y + CALENDAR_Y, FONT_BOLD, UI_STRONG, text);
  for (int i = 0; i < 2; i++)
  {
    Rect arrow = GetArrow(i);
    SYMBOL_Draw((i == 0) ? SYMBOL_LEFT : SYMBOL_RIGHT, content.X + arrow.X + 7, content.Y + arrow.Y + 7, UI_TEXT);
  }

  for (int i = 0; i < 7; i++)
  {
    char name[3] = {g_Days[i][0], g_Days[i][1], '\0'};
    GFX_DrawTextCentered((Rect){gridX + i * DAY_WIDTH, gridY, DAY_WIDTH, 20}, FONT_SMALL, UI_MUTED, name);
  }

  int position = GetDayOfWeek(year, month, 1);
  int count = GetDaysInMonth(year, month);
  for (int day = 1; day <= count; day++, position++)
  {
    Rect cell = {gridX + position % 7 * DAY_WIDTH, gridY + 26 + position / 7 * DAY_HEIGHT, DAY_WIDTH, DAY_HEIGHT};
    bool isToday = g_Offset == 0 && day == now.Day;
    if (isToday)
    {
      GFX_FillCircle(cell.X + DAY_WIDTH / 2, cell.Y + DAY_HEIGHT / 2, 15, UI_ACCENT);
    }
    snprintf(text, sizeof(text), "%d", day);
    GFX_DrawTextCentered(cell, isToday ? FONT_BOLD : FONT_NORMAL,
                         isToday ? UI_ON_ACCENT : (position % 7 >= 5) ? UI_MUTED : UI_TEXT, text);
  }
}

static void DrawStatus(Rect content)
{
  HeapStats heap = HEAP_GetStats();
  uint32_t minutes = PIT_GetMilliseconds() / 60000;
  Rect bar = {content.X + PADDING, content.Y + STATUS_Y + 40, WIDTH - 2 * PADDING, 4};
  char text[48];

  GFX_FillRect((Rect){content.X, content.Y + STATUS_Y, WIDTH, 1}, UI_LINE);
  GFX_DrawText(bar.X, content.Y + STATUS_Y + 16, FONT_SMALL, UI_TEXT, "Memory");
  snprintf(text, sizeof(text), "%lu of %lu MB", heap.Used >> 20, heap.Total >> 20);
  GFX_DrawTextRight(bar.X + bar.Width, content.Y + STATUS_Y + 16, FONT_SMALL, UI_MUTED, text);
  GFX_FillRounded(bar, 2, UI_CARD_ACTIVE);
  bar.Width = max(bar.Width * (int)(heap.Used / 1024) / (int)(heap.Total / 1024), 4);
  GFX_FillRounded(bar, 2, UI_ACCENT);

  snprintf(text, sizeof(text), "%lu h %lu min", minutes / 60, minutes % 60);
  GFX_DrawText(content.X + PADDING, content.Y + STATUS_Y + 56, FONT_SMALL, UI_TEXT, "Running for");
  GFX_DrawTextRight(content.X + WIDTH - PADDING, content.Y + STATUS_Y + 56, FONT_SMALL, UI_MUTED, text);
  GFX_DrawText(content.X + PADDING, content.Y + STATUS_Y + 78, FONT_SMALL, UI_TEXT, "Files");
  GFX_DrawTextRight(content.X + WIDTH - PADDING, content.Y + STATUS_Y + 78, FONT_SMALL, UI_MUTED,
                    FS_IsPersistent() ? "Saved on the disk" : "Only in memory");
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  DateTime now = GetTime();
  char text[48];

  snprintf(text, sizeof(text), "%02u:%02u:%02u", now.Hour, now.Minute, now.Second);
  GFX_DrawText(content.X + PADDING - 1, content.Y + 16, FONT_HUGE, UI_STRONG, text);
  snprintf(text, sizeof(text), "%s, %u %s", g_Days[GetDayOfWeek(now.Year, now.Month, now.Day)], now.Day, g_Months[now.Month - 1]);
  GFX_DrawText(content.X + PADDING, content.Y + 54, FONT_NORMAL, UI_MUTED, text);
  GFX_FillRect((Rect){content.X, content.Y + 86, WIDTH, 1}, UI_LINE);
  DrawCalendar(content, now);
  DrawStatus(content);
}

static void OnOpen(Window *window)
{
  (void)window;
  g_Offset = 0;
}

static void ChangeMonth(int amount)
{
  g_Offset = max(min(g_Offset + amount, 1200), -1200);
  WINDOW_Invalidate(&g_TodayWindow);
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  for (int i = 0; i < 2; i++)
  {
    if (RECT_Contains(GetArrow(i), x, y))
    {
      ChangeMonth((i == 0) ? -1 : 1);
    }
  }
}

static void OnWheel(Window *window, int amount)
{
  (void)window;
  ChangeMonth(amount);
}

static void OnKey(Window *window, int key)
{
  (void)window;
  if (key == KEY_LEFT || key == KEY_RIGHT)
  {
    ChangeMonth((key == KEY_LEFT) ? -1 : 1);
  }
  else if (key == KEY_ESCAPE)
  {
    WINDOW_Close(&g_TodayWindow);
  }
}

static void OnTick(Window *window)
{
  WINDOW_Invalidate(window);
}
