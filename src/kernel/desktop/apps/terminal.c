#include "../desktop.h"
#include "apps.h"
#include <core/memory.h>
#include <core/minmax.h>
#include <drivers/console/framebuffer.h>
#include <drivers/console/theme.h>
#include <drivers/keyboard.h>
#include <shell/line_editor.h>
#include <stddef.h>

// The console, in a window. The shell and the programs don't know about it.

#define COLUMNS 100
#define ROWS 32
#define CELL_WIDTH 8
#define CELL_HEIGHT 18
#define GLYPH_HEIGHT 16
#define GLYPH_TOP 1
#define PADDING_X 16
#define PADDING_Y 10
#define CURSOR_HEIGHT 2
#define HISTORY_ROWS 500 // lines which aren't on the screen anymore
#define WHEEL_ROWS 3
#define SCROLLBAR_WIDTH 4

typedef struct
{
  char Character;
  uint8_t Color;
} Cell;

static Cell g_Cells[ROWS][COLUMNS];
static int g_CursorX = -1, g_CursorY = -1; // -1 if it is hidden

// Ring buffer. The scroll is how many lines of it are visible, over those of the screen.
static Cell g_History[HISTORY_ROWS][COLUMNS];
static int g_HistoryCount = 0;
static int g_NextHistory = 0;
static int g_Scroll = 0;

// Cells which changed since they were drawn
static Rect g_Changed;

static void Draw(Window *window, Rect content);
static void OnKey(Window *window, int key);
static void OnWheel(Window *window, int amount);

Window g_TerminalWindow = {
    .Title = "Terminal",
    .Frame = {0, 0, COLUMNS * CELL_WIDTH + 2 * PADDING_X, WINDOW_HEADER_HEIGHT + ROWS * CELL_HEIGHT + 2 * PADDING_Y},
    .Draw = Draw,
    .OnKey = OnKey,
    .OnWheel = OnWheel,
};

// The row is relative to the window
static Cell GetVisibleCell(int x, int y)
{
  if (y >= g_Scroll)
  {
    return g_Cells[y - g_Scroll][x];
  }
  return g_History[(g_NextHistory - g_Scroll + y + HISTORY_ROWS) % HISTORY_ROWS][x];
}

static void SetScroll(int scroll)
{
  scroll = max(min(scroll, g_HistoryCount), 0);
  if (scroll != g_Scroll)
  {
    g_Scroll = scroll;
    WINDOW_Invalidate(&g_TerminalWindow);
  }
}

static Rect GetCellRect(int x, int y)
{
  return (Rect){PADDING_X + x * CELL_WIDTH, PADDING_Y + y * CELL_HEIGHT, CELL_WIDTH, CELL_HEIGHT};
}

static void DrawCells(Rect content, int firstColumn, int lastColumn, int firstRow, int lastRow)
{
  for (int y = firstRow; y <= lastRow; y++)
  {
    for (int x = firstColumn; x <= lastColumn; x++)
    {
      Cell cell = GetVisibleCell(x, y);
      Rect rect = GetCellRect(x, y);
      rect.X += content.X;
      rect.Y += content.Y;

      int background = cell.Color >> 4;
      if (background != COLOR_BACKGROUND) // which is already there
      {
        GFX_FillRect(rect, 0xFF000000 | g_Theme[background]);
      }
      if (cell.Character == ' ' || cell.Character == '\0')
      {
        continue;
      }

      uint32_t color = g_Theme[cell.Color & 0x0F];
      if (cell.Character > ' ' && cell.Character < 127)
      {
        char text[2] = {cell.Character, '\0'};
        GFX_DrawText(rect.X, rect.Y, FONT_MONO, 0xFF000000 | color, text);
        continue;
      }

      // The first and last lines of the glyph are repeated between the lines, so that
      // the characters used to draw boxes touch each other
      const uint8_t *glyph = FRAMEBUFFER_GetGlyph(cell.Character);
      uint8_t padded[CELL_HEIGHT];
      for (int line = 0; line < CELL_HEIGHT; line++)
      {
        padded[line] = glyph[min(max(line - GLYPH_TOP, 0), GLYPH_HEIGHT - 1)];
      }
      GFX_DrawTerminalGlyph(rect.X, rect.Y, padded, color);
      GFX_DrawTerminalGlyph(rect.X, rect.Y + CELL_HEIGHT - GLYPH_HEIGHT, padded + CELL_HEIGHT - GLYPH_HEIGHT, color);
    }
  }
}

static void Draw(Window *window, Rect content)
{
  Rect clip = GFX_GetClip();
  int left = clip.X - content.X - PADDING_X;
  int top = clip.Y - content.Y - PADDING_Y;

  // its colors don't depend on the theme
  GFX_FillGradient(content, (Corners){0, 0, WINDOW_RADIUS, WINDOW_RADIUS}, 0xFF000000 | g_Theme[COLOR_BACKGROUND],
                   0xFF000000 | g_Theme[COLOR_BACKGROUND]);

  DrawCells(content, max(left / CELL_WIDTH, 0), min((left + clip.Width) / CELL_WIDTH, COLUMNS - 1),
            max(top / CELL_HEIGHT, 0), min((top + clip.Height) / CELL_HEIGHT, ROWS - 1));

  if (g_CursorX >= 0 && g_CursorY + g_Scroll < ROWS)
  {
    Rect rect = GetCellRect(g_CursorX, g_CursorY + g_Scroll);
    GFX_FillRect((Rect){content.X + rect.X, content.Y + rect.Y + CELL_HEIGHT - CURSOR_HEIGHT, CELL_WIDTH, CURSOR_HEIGHT},
                 0xFF000000 | g_Theme[WINDOW_IsFocused(window) ? COLOR_ACCENT : COLOR_MUTED]);
  }

  // which part is visible, if it isn't the end
  if (g_Scroll > 0)
  {
    int height = ROWS * CELL_HEIGHT;
    int rows = g_HistoryCount + ROWS;
    int barHeight = max(height * ROWS / rows, 20);
    Rect bar = {content.X + content.Width - 10, content.Y + PADDING_Y + (height - barHeight) * (g_HistoryCount - g_Scroll) / g_HistoryCount,
                SCROLLBAR_WIDTH, barHeight};
    GFX_FillRounded(bar, SCROLLBAR_WIDTH / 2, 0xFF000000 | g_Theme[COLOR_MUTED]);
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  // programs could use these keys, but the shell doesn't
  if ((key == KEY_PAGE_UP || key == KEY_PAGE_DOWN) && LINE_IsReading())
  {
    SetScroll(g_Scroll + ((key == KEY_PAGE_UP) ? ROWS - 1 : 1 - ROWS));
    return;
  }
  if (key < KEY_PRINT_SCREEN) // the others are only for the desktop
  {
    SetScroll(0); // show what is written
    KEYBOARD_SendToConsole(key);
  }
}

static void OnWheel(Window *window, int amount)
{
  (void)window;
  SetScroll(g_Scroll - amount * WHEEL_ROWS);
}

// ---- The driver ----

static void OnScroll(void)
{
  memcpy(g_History[g_NextHistory], g_Cells[0], sizeof(g_Cells[0]));
  g_NextHistory = (g_NextHistory + 1) % HISTORY_ROWS;
  g_HistoryCount = min(g_HistoryCount + 1, HISTORY_ROWS);
  if (g_Scroll > 0)
  {
    SetScroll(g_Scroll + 1); // the same lines stay visible
  }
}

static void DrawCell(int x, int y, char c, uint8_t color)
{
  g_Cells[y][x] = (Cell){c, color};
  g_Changed = RECT_Union(g_Changed, GetCellRect(x, y));
  if (x == g_CursorX && y == g_CursorY)
  {
    g_CursorX = g_CursorY = -1; // drawing a cell erases the cursor
  }
}

static void DrawCursor(int x, int y)
{
  g_CursorX = x;
  g_CursorY = y;
  g_Changed = RECT_Union(g_Changed, GetCellRect(x, y));
}

static void HideCursor(void)
{
  g_CursorX = g_CursorY = -1;
}

const ConsoleDriver *TERMINAL_GetConsoleDriver(void)
{
  static const ConsoleDriver driver = {
      .Name = "Desktop terminal",
      .Width = COLUMNS,
      .Height = ROWS,
      .DrawCell = DrawCell,
      .DrawCursor = DrawCursor,
      .HideCursor = HideCursor,
      .OnScroll = OnScroll,
  };
  return &driver;
}

void TERMINAL_InvalidateChanges(void)
{
  if (!RECT_IsEmpty(g_Changed))
  {
    if (g_Scroll > 0)
    {
      WINDOW_Invalidate(&g_TerminalWindow); // everything is in another position
    }
    else
    {
      WINDOW_InvalidatePart(&g_TerminalWindow, g_Changed);
    }
    g_Changed = (Rect){0, 0, 0, 0};
  }
}

void TERMINAL_RunCommand(const char *command)
{
  WINDOW_Open(&g_TerminalWindow);
  if (!LINE_IsWaiting())
  {
    // the keys would go to another program
    DESKTOP_Notify("The terminal is busy", "Finish what is in it, and try again.");
    return;
  }
  SetScroll(0);
  for (; *command; command++)
  {
    KEYBOARD_SendToConsole(*command);
  }
  KEYBOARD_SendToConsole('\n');
}
