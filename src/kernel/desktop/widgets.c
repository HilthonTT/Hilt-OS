#include "widgets.h"
#include "icons.h"
#include "window.h"
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/pit.h>
#include <drivers/rtc.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <stdio.h>
#include <version.h>

#define MARGIN 20
#define PANEL_WIDTH 248
#define PANEL_GAP 14
#define PADDING 18
#define GREETING_HEIGHT 116
#define CALENDAR_HEIGHT 254
#define SYSTEM_HEIGHT 134
#define TOP_BAR_HEIGHT 48
#define DAY_WIDTH 30
#define DAY_HEIGHT 28

static const char *const g_Months[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"};
static const char *const g_Days[] = {
    "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};

static DateTime g_Time;
static uint32_t g_UptimeMinutes;
static HeapStats g_Heap;

static const Rect g_Greeting = {MARGIN, MARGIN, PANEL_WIDTH, GREETING_HEIGHT};
static const Rect g_Calendar = {MARGIN, MARGIN + GREETING_HEIGHT + PANEL_GAP, PANEL_WIDTH, CALENDAR_HEIGHT};
static const Rect g_System = {
    MARGIN, MARGIN + GREETING_HEIGHT + CALENDAR_HEIGHT + 2 * PANEL_GAP, PANEL_WIDTH, SYSTEM_HEIGHT};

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

static void DrawPanel(Rect rect)
{
  GFX_DrawShadow(rect, WINDOW_RADIUS, 20, 70);
  GFX_DrawGlass(rect, CORNERS_All(WINDOW_RADIUS), UI_GLASS_TOP, UI_GLASS_BOTTOM);
  GFX_DrawOutline(rect, CORNERS_All(WINDOW_RADIUS), UI_OUTLINE);
}

// Captions are in capital letters
static void DrawCaption(int x, int y, const char *text)
{
  char upper[48];
  size_t length = 0;
  for (; text[length] != '\0' && length < sizeof(upper) - 1; length++)
  {
    char c = text[length];
    upper[length] = (c >= 'a' && c <= 'z') ? c - 'a' + 'A' : c;
  }
  upper[length] = '\0';
  GFX_DrawText(x, y, FONT_CAPTION, UI_MUTED, upper);
}

static const char *GetDayName(void)
{
  return g_Days[GetDayOfWeek(g_Time.Year, g_Time.Month, g_Time.Day)];
}

static void DrawGreeting(void)
{
  Rect rect = g_Greeting;
  char text[48];
  const char *greeting = (g_Time.Hour < 5)    ? "Good night"
                         : (g_Time.Hour < 12) ? "Good morning"
                         : (g_Time.Hour < 18) ? "Good afternoon"
                                              : "Good evening";
  bool isDay = g_Time.Hour >= 6 && g_Time.Hour < 20;

  DrawPanel(rect);
  snprintf(text, sizeof(text), "%s %u %s", GetDayName(), g_Time.Day, g_Months[g_Time.Month - 1]);
  DrawCaption(rect.X + PADDING, rect.Y + 17, text);
  SYMBOL_Draw(isDay ? SYMBOL_SUN : SYMBOL_MOON, rect.X + PANEL_WIDTH - PADDING - SYMBOL_SIZE, rect.Y + 16, UI_ACCENT);
  GFX_DrawText(rect.X + PADDING - 1, rect.Y + 38, FONT_HUGE, UI_STRONG, greeting);
  GFX_DrawText(rect.X + PADDING, rect.Y + 81, FONT_NORMAL, UI_MUTED, "Welcome to " OS_NAME);
}

static void DrawCalendar(void)
{
  Rect rect = g_Calendar;
  char text[32];
  int gridX = rect.X + (PANEL_WIDTH - 7 * DAY_WIDTH) / 2;

  DrawPanel(rect);
  snprintf(text, sizeof(text), "%s %u", g_Months[g_Time.Month - 1], g_Time.Year);
  GFX_DrawText(rect.X + PADDING + 4, rect.Y + 16, FONT_BOLD, UI_STRONG, text);

  for (int i = 0; i < 7; i++)
  {
    char letter[2] = {g_Days[i][0], '\0'};
    GFX_DrawTextCentered((Rect){gridX + i * DAY_WIDTH, rect.Y + 44, DAY_WIDTH, 20}, FONT_CAPTION, UI_MUTED, letter);
  }

  int position = GetDayOfWeek(g_Time.Year, g_Time.Month, 1);
  int count = GetDaysInMonth(g_Time.Year, g_Time.Month);
  for (int day = 1; day <= count; day++, position++)
  {
    Rect cell = {gridX + position % 7 * DAY_WIDTH, rect.Y + 68 + position / 7 * DAY_HEIGHT, DAY_WIDTH, DAY_HEIGHT};
    bool isToday = day == g_Time.Day;
    if (isToday)
    {
      GFX_FillRounded((Rect){cell.X + 2, cell.Y + 1, 26, 26}, 8, 0xFFF1F1F4);
    }
    snprintf(text, sizeof(text), "%d", day);
    GFX_DrawTextCentered(cell, isToday ? FONT_BOLD : FONT_SMALL,
                         isToday ? UI_DARK : (position % 7 >= 5) ? UI_MUTED : UI_TEXT, text);
  }
}

static void DrawSystem(void)
{
  Rect rect = g_System;
  int width = PANEL_WIDTH - 2 * PADDING;
  char text[48];

  DrawPanel(rect);
  DrawCaption(rect.X + PADDING, rect.Y + 17, "System");
  SYMBOL_Draw(SYMBOL_ACTIVITY, rect.X + PANEL_WIDTH - PADDING - SYMBOL_SIZE, rect.Y + 16, UI_MUTED);

  Rect bar = {rect.X + PADDING, rect.Y + 43, width, 6};
  GFX_FillRounded(bar, 3, 0x28FFFFFF);
  bar.Width = max(width * (int)(g_Heap.Used / 1024) / (int)(g_Heap.Total / 1024), 6);
  GFX_FillRounded(bar, 3, 0xFFF1F1F4);

  snprintf(text, sizeof(text), "Memory %lu of %lu MB", g_Heap.Used >> 20, g_Heap.Total >> 20);
  GFX_DrawText(rect.X + PADDING, rect.Y + 59, FONT_SMALL, UI_TEXT, text);
  snprintf(text, sizeof(text), "Up for %lu h %lu min", g_UptimeMinutes / 60, g_UptimeMinutes % 60);
  GFX_DrawText(rect.X + PADDING, rect.Y + 80, FONT_SMALL, UI_TEXT, text);
  GFX_DrawText(rect.X + PADDING, rect.Y + 101, FONT_SMALL, UI_TEXT,
               FS_IsPersistent() ? "Files are saved on the disk" : "Files are only in memory");
}

static void DrawTopBar(int screenWidth)
{
  const char *day = GetDayName();
  const char *month = g_Months[g_Time.Month - 1];
  char text[48];

  snprintf(text, sizeof(text), "%u:%02u   %c%c%c %u %c%c%c", g_Time.Hour, g_Time.Minute, day[0], day[1], day[2],
           g_Time.Day, month[0], month[1], month[2]);
  // the shadow keeps it readable over bright images
  GFX_DrawTextCentered((Rect){1, 13, screenWidth, 26}, FONT_TITLE, 0x60000000, text);
  GFX_DrawTextCentered((Rect){0, 12, screenWidth, 26}, FONT_TITLE, UI_STRONG, text);
}

void WIDGETS_Draw(int screenWidth)
{
  static const struct
  {
    const Rect *Area;
    void (*Draw)(void);
  } panels[] = {{&g_Greeting, DrawGreeting}, {&g_Calendar, DrawCalendar}, {&g_System, DrawSystem}};

  Rect clip = GFX_GetClip();
  for (int i = 0; i < 3; i++)
  {
    if (!RECT_IsEmpty(RECT_Intersect(clip, RECT_Grow(*panels[i].Area, 20))))
    {
      panels[i].Draw();
    }
  }
  if (clip.Y < TOP_BAR_HEIGHT)
  {
    DrawTopBar(screenWidth);
  }
}

Rect WIDGETS_Update(int screenWidth)
{
  DateTime now = RTC_GetDateTime();
  uint32_t uptime = PIT_GetMilliseconds() / 60000;
  HeapStats heap = HEAP_GetStats();
  Rect changed = {0, 0, 0, 0};

  // a broken clock must not crash the calendar
  now.Month = max(min(now.Month, 12), 1);

  Rect topBar = {screenWidth / 2 - 160, 0, 320, TOP_BAR_HEIGHT};
  if (now.Day != g_Time.Day || now.Month != g_Time.Month)
  {
    changed = g_Calendar;
  }
  if (now.Minute != g_Time.Minute || now.Hour != g_Time.Hour)
  {
    changed = RECT_Union(changed, RECT_Union(topBar, g_Greeting));
  }
  if (uptime != g_UptimeMinutes || heap.Used >> 20 != g_Heap.Used >> 20)
  {
    changed = RECT_Union(changed, g_System);
  }

  g_Time = now;
  g_UptimeMinutes = uptime;
  g_Heap = heap;
  return changed;
}
