#include "../controls.h"
#include "apps.h"
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/pit.h>
#include <mm/heap.h>
#include <process/process.h>
#include <stddef.h>
#include <stdio.h>

// Shows what the programs use of the processor and the memory, and stops them

#define WIDTH 720
#define HEIGHT 520
#define PADDING 20
#define CHART_Y 20
#define CHART_HEIGHT 150
#define CHART_TOP 46 // of the bars, in the card
#define CHART_GAP 14
#define HISTORY 60 // seconds
#define TABLE_Y (CHART_Y + CHART_HEIGHT + 20)
#define ROW_Y (TABLE_Y + 28)
#define ROW_HEIGHT 38
#define BUTTON_WIDTH 70

typedef struct
{
  int Id;
  uint32_t Time; // of the processor, when it was measured
  int Usage;     // percentage
} Usage;

static Usage g_Usages[PROCESS_MAX_COUNT];
static uint8_t g_Processor[HISTORY], g_Memory[HISTORY]; // percentages; the last one is the newest
static uint64_t g_LastUpdate = 0;
static int g_FirstRow = 0;

static void Draw(Window *window, Rect content);
static void OnOpen(Window *window);
static void OnClick(Window *window, int x, int y);
static void OnWheel(Window *window, int amount);
static void OnTick(Window *window);

Window g_MonitorWindow = {
    .Title = "Monitor",
    .Frame = {0, 0, WIDTH, HEIGHT + WINDOW_HEADER_HEIGHT},
    .CanResize = true,
    .Draw = Draw,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnWheel = OnWheel,
    .OnTick = OnTick,
};

// ---- Measuring ----

static void AddToHistory(uint8_t *history, int value)
{
  memmove(history, history + 1, HISTORY - 1);
  history[HISTORY - 1] = max(min(value, 100), 0);
}

static int Measure(void) // returns the usage of all the programs together
{
  uint64_t now = PIT_GetMilliseconds();
  uint32_t elapsed = max((uint32_t)(now - g_LastUpdate), 1u);
  int total = 0;

  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    const Process *process = PROCESS_Get(i);
    Usage *usage = &g_Usages[i];
    if (process == NULL)
    {
      *usage = (Usage){0};
      continue;
    }
    uint32_t before = (usage->Id == process->Id) ? usage->Time : process->ProcessorTime;
    int percentage = min((process->ProcessorTime - before) * 100 / elapsed, 100u);
    *usage = (Usage){process->Id, process->ProcessorTime, percentage};
    total += percentage;
  }
  g_LastUpdate = now;
  return total;
}

static void OnOpen(Window *window)
{
  (void)window;
  memset(g_Processor, 0, sizeof(g_Processor));
  memset(g_Memory, 0, sizeof(g_Memory));
  Measure();
}

static void OnTick(Window *window)
{
  if (PIT_GetMilliseconds() - g_LastUpdate < 500)
  {
    return; // it was just opened
  }
  HeapStats heap = HEAP_GetStats();
  AddToHistory(g_Processor, Measure());
  AddToHistory(g_Memory, (heap.Used / 1024) * 100 / (heap.Total / 1024));
  WINDOW_Invalidate(window);
}

// ---- Table ----

static int GetProcesses(int *indicesOut)
{
  int count = 0;
  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    if (PROCESS_Get(i) != NULL)
    {
      indicesOut[count++] = i;
    }
  }
  return count;
}

static int GetVisibleRows(void)
{
  return max((WINDOW_GetContent(&g_MonitorWindow).Height - ROW_Y - 8) / ROW_HEIGHT, 0);
}

static Rect GetStopButton(int row)
{
  int width = WINDOW_GetContent(&g_MonitorWindow).Width;
  return (Rect){width - PADDING - 8 - BUTTON_WIDTH, ROW_Y + row * ROW_HEIGHT + 5, BUTTON_WIDTH, ROW_HEIGHT - 10};
}

// ---- Drawing ----

static void DrawChart(Rect card, const char *label, const char *value, const uint8_t *history)
{
  int height = card.Height - CHART_TOP - 14;
  int bottom = card.Y + CHART_TOP + height;
  int step = (card.Width - 28) / HISTORY;
  int left = card.X + (card.Width - step * HISTORY) / 2;

  CONTROL_DrawCard(card, true, true);
  GFX_DrawText(card.X + 16, card.Y + 13, FONT_BOLD, UI_STRONG, label);
  GFX_DrawTextRight(card.X + card.Width - 16, card.Y + 14, FONT_SMALL, UI_MUTED, value);
  for (int i = 0; i <= 2; i++)
  {
    GFX_FillRect((Rect){left, card.Y + CHART_TOP + i * height / 2, step * HISTORY, 1}, UI_CARD_ACTIVE);
  }
  for (int i = 0; i < HISTORY; i++)
  {
    int size = history[i] * height / 100;
    if (size > 0)
    {
      GFX_FillRect((Rect){left + i * step, bottom - size, max(step - 1, 1), size}, UI_ACCENT);
    }
  }
}

static void DrawTable(Rect content)
{
  int indices[PROCESS_MAX_COUNT];
  int count = GetProcesses(indices);
  int x = content.X + PADDING + 16;
  int right = content.X + content.Width - PADDING - 8 - BUTTON_WIDTH;
  char text[32];

  GFX_DrawText(x, content.Y + TABLE_Y, FONT_SMALL, UI_MUTED, "Program");
  GFX_DrawTextRight(right - 220, content.Y + TABLE_Y, FONT_SMALL, UI_MUTED, "Id");
  GFX_DrawTextRight(right - 120, content.Y + TABLE_Y, FONT_SMALL, UI_MUTED, "Processor");
  GFX_DrawTextRight(right - 30, content.Y + TABLE_Y, FONT_SMALL, UI_MUTED, "Memory");

  if (count == 0)
  {
    GFX_DrawTextCentered((Rect){content.X, content.Y + ROW_Y + 30, content.Width, 24}, FONT_NORMAL, UI_MUTED,
                         "No programs are running. Open Notes or Tetris to see them here.");
  }

  g_FirstRow = max(min(g_FirstRow, count - GetVisibleRows()), 0);
  for (int row = 0; row < min(count - g_FirstRow, GetVisibleRows()); row++)
  {
    int index = indices[g_FirstRow + row];
    const Process *process = PROCESS_Get(index);
    int y = content.Y + ROW_Y + row * ROW_HEIGHT;
    int textY = y + (ROW_HEIGHT - FONT_GetLineHeight(FONT_NORMAL)) / 2;

    if (row % 2 == 0)
    {
      GFX_FillRounded((Rect){content.X + PADDING, y, content.Width - 2 * PADDING, ROW_HEIGHT}, CONTROL_RADIUS, UI_CARD);
    }
    GFX_DrawText(x, textY, FONT_BOLD, UI_STRONG, PROCESS_GetName(process));
    snprintf(text, sizeof(text), "%d", process->Id);
    GFX_DrawTextRight(right - 220, textY, FONT_NORMAL, UI_TEXT, text);
    snprintf(text, sizeof(text), "%d%%", (g_Usages[index].Id == process->Id) ? g_Usages[index].Usage : 0);
    GFX_DrawTextRight(right - 120, textY, FONT_NORMAL, UI_TEXT, text);
    snprintf(text, sizeof(text), "%lu KB", process->MemorySize / 1024);
    GFX_DrawTextRight(right - 30, textY, FONT_NORMAL, UI_TEXT, text);
    CONTROL_DrawButton(CONTROL_Place(content, GetStopButton(row)), BUTTON_DANGER, "Stop");
  }
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  HeapStats heap = HEAP_GetStats();
  int width = (content.Width - 2 * PADDING - CHART_GAP) / 2;
  Rect card = {content.X + PADDING, content.Y + CHART_Y, width, CHART_HEIGHT};
  char text[32];

  snprintf(text, sizeof(text), "%d%%", g_Processor[HISTORY - 1]);
  DrawChart(card, "Processor", text, g_Processor);
  card.X += width + CHART_GAP;
  snprintf(text, sizeof(text), "%lu of %lu MB", heap.Used >> 20, heap.Total >> 20);
  DrawChart(card, "Memory", text, g_Memory);
  DrawTable(content);
}

// ---- Input ----

static void OnClick(Window *window, int x, int y)
{
  int indices[PROCESS_MAX_COUNT];
  int count = GetProcesses(indices);
  for (int row = 0; row < min(count - g_FirstRow, GetVisibleRows()); row++)
  {
    if (RECT_Contains(GetStopButton(row), x, y))
    {
      PROCESS_Get(indices[g_FirstRow + row])->MustStop = true;
      WINDOW_Invalidate(window);
    }
  }
}

static void OnWheel(Window *window, int amount)
{
  g_FirstRow += amount;
  WINDOW_Invalidate(window);
}
