#include "console.h"
#include <mm/heap.h>
#include <stddef.h>

#define TAB_SIZE 4

typedef struct
{
  char Character;
  uint8_t Color;
} Cell;

static const ConsoleDriver *g_Driver = NULL;
static const ConsoleDriver *g_FirstDriver = NULL;

// Contents of the screen. Video memory is very slow to read, so we never do it.
static Cell *g_Cells;

static int g_X = 0, g_Y = 0;
static uint8_t g_Color = CONSOLE_DEFAULT_COLOR;
static bool g_CursorVisible = true;

static Cell *GetCell(int x, int y)
{
  return &g_Cells[y * g_Driver->Width + x];
}

static void DrawCell(int x, int y)
{
  const Cell *cell = GetCell(x, y);
  g_Driver->DrawCell(x, y, cell->Character, cell->Color);
}

static void DrawCursor(void)
{
  if (g_CursorVisible)
  {
    g_Driver->DrawCursor(g_X, g_Y);
  }
}

static void UpdateCell(int x, int y, Cell newCell)
{
  Cell *cell = GetCell(x, y);

  // when scrolling, most of the cells stay the same
  if (cell->Character != newCell.Character || cell->Color != newCell.Color)
  {
    *cell = newCell;
    DrawCell(x, y);
  }
}

static void Scroll(void)
{
  if (g_Driver->OnScroll != NULL)
  {
    g_Driver->OnScroll();
  }
  for (int y = CONSOLE_GetHeaderHeight(); y < g_Driver->Height - 1; y++)
  {
    for (int x = 0; x < g_Driver->Width; x++)
    {
      UpdateCell(x, y, *GetCell(x, y + 1));
    }
  }

  for (int x = 0; x < g_Driver->Width; x++)
  {
    UpdateCell(x, g_Driver->Height - 1, (Cell){' ', g_Color});
  }

  g_Y--;
}

bool CONSOLE_Initialize(const ConsoleDriver *driver)
{
  g_Cells = kmalloc(driver->Width * driver->Height * sizeof(Cell));
  if (g_Cells == NULL)
  {
    return false;
  }

  g_FirstDriver = driver;
  CONSOLE_SetDriver(driver);
  return true;
}

void CONSOLE_SetDriver(const ConsoleDriver *driver)
{
  g_Driver = driver;
  g_Color = CONSOLE_DEFAULT_COLOR;
  for (int x = 0; x < driver->Width * driver->HeaderHeight; x++)
  {
    g_Cells[x] = (Cell){' ', CONSOLE_DEFAULT_COLOR};
  }
  CONSOLE_Clear();
}

void CONSOLE_RestoreDriver(void)
{
  if (g_Driver != g_FirstDriver)
  {
    CONSOLE_SetDriver(g_FirstDriver);
  }
}

int CONSOLE_GetHeaderHeight(void)
{
  return g_Driver->HeaderHeight;
}

const ConsoleDriver *CONSOLE_GetDriver(void)
{
  return g_Driver;
}

void CONSOLE_Redraw(void)
{
  for (int y = 0; y < g_Driver->Height; y++)
  {
    for (int x = 0; x < g_Driver->Width; x++)
    {
      DrawCell(x, y);
    }
  }
  DrawCursor();
}

void CONSOLE_Clear(void)
{
  for (int i = g_Driver->Width * CONSOLE_GetHeaderHeight(); i < g_Driver->Width * g_Driver->Height; i++)
  {
    g_Cells[i] = (Cell){' ', g_Color};
  }

  g_X = 0;
  g_Y = CONSOLE_GetHeaderHeight();
  CONSOLE_Redraw();
}

void CONSOLE_PutChar(char c)
{
  if (g_Driver == NULL)
  {
    return; // too early, but the serial port gets it anyway
  }

  DrawCell(g_X, g_Y); // erase the cursor

  switch (c)
  {
  case '\n':
    g_X = 0;
    g_Y++;
    break;

  case '\r':
    g_X = 0;
    break;

  case '\t':
    g_X += TAB_SIZE - g_X % TAB_SIZE;
    break;

  case '\b':
    if (g_X > 0)
    {
      g_X--;
    }
    else if (g_Y > CONSOLE_GetHeaderHeight())
    {
      g_X = g_Driver->Width - 1;
      g_Y--;
    }
    break;

  default:
    UpdateCell(g_X, g_Y, (Cell){c, g_Color});
    g_X++;
    break;
  }

  if (g_X >= g_Driver->Width)
  {
    g_X = 0;
    g_Y++;
  }
  if (g_Y >= g_Driver->Height)
  {
    Scroll();
  }

  DrawCursor();
}

void CONSOLE_SetColor(uint8_t color)
{
  g_Color = color;
}

uint8_t CONSOLE_GetColor(void)
{
  return g_Color;
}

void CONSOLE_ShowCursor(bool visible)
{
  g_CursorVisible = visible;

  if (visible)
  {
    DrawCursor();
  }
  else
  {
    DrawCell(g_X, g_Y);
    g_Driver->HideCursor();
  }
}

void CONSOLE_SetCell(int x, int y, char c, uint8_t color)
{
  UpdateCell(x, y, (Cell){c, color});
}

void CONSOLE_SetText(int x, int y, int width, const char *text, uint8_t color)
{
  for (int i = 0; i < width; i++)
  {
    CONSOLE_SetCell(x + i, y, *text ? *text : ' ', color);
    if (*text)
    {
      text++;
    }
  }
}

void CONSOLE_SetCursor(int x, int y)
{
  DrawCell(g_X, g_Y); // erase it
  g_X = x;
  g_Y = y;
  DrawCursor();
}
