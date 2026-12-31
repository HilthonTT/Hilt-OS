#include <hilt.h>
#include <window.h>

// Finds the mines, without stepping on them. In a window.

#define COLUMNS 12
#define ROWS 12
#define MINE_COUNT 22
#define TILE 34
#define GAP 2
#define PADDING 18
#define TOP 62 // of the board
#define WIDTH (2 * PADDING + COLUMNS * TILE - GAP)
#define HEIGHT (TOP + ROWS * TILE - GAP + PADDING)

typedef struct
{
  bool HasMine, IsOpen, HasFlag;
  int Neighbors; // mines around it
} Cell;

typedef enum
{
  GAME_NEW, // the mines are placed after the first click, so it is never one of them
  GAME_PLAYING,
  GAME_WON,
  GAME_LOST,
} State;

static Cell g_Cells[ROWS][COLUMNS];
static State g_State = GAME_NEW;
static uint32_t g_StartTime = 0, g_Seconds = 0;
static int g_CursorX = -1, g_CursorY = 0; // for the keyboard; -1 if it isn't used

// ---- The game ----

static bool IsInside(int x, int y)
{
  return x >= 0 && x < COLUMNS && y >= 0 && y < ROWS;
}

static void PlaceMines(int firstX, int firstY)
{
  for (int placed = 0; placed < MINE_COUNT;)
  {
    int x = Random(COLUMNS), y = Random(ROWS);
    bool isNear = x >= firstX - 1 && x <= firstX + 1 && y >= firstY - 1 && y <= firstY + 1;
    if (g_Cells[y][x].HasMine || isNear)
    {
      continue;
    }
    g_Cells[y][x].HasMine = true;
    placed++;
    for (int i = 0; i < 9; i++)
    {
      int otherX = x + i % 3 - 1, otherY = y + i / 3 - 1;
      if (IsInside(otherX, otherY))
      {
        g_Cells[otherY][otherX].Neighbors++;
      }
    }
  }
}

static void Restart(void)
{
  memset(g_Cells, 0, sizeof(g_Cells));
  g_State = GAME_NEW;
  g_Seconds = 0;
}

// Without mines around it, the neighbors are opened too
static void OpenCell(int x, int y)
{
  static uint8_t pending[ROWS * COLUMNS][2];
  int count = 0;

  g_Cells[y][x].IsOpen = true;
  pending[count][0] = x;
  pending[count++][1] = y;
  while (count > 0)
  {
    count--;
    x = pending[count][0];
    y = pending[count][1];
    if (g_Cells[y][x].Neighbors > 0)
    {
      continue;
    }
    for (int i = 0; i < 9; i++)
    {
      int otherX = x + i % 3 - 1, otherY = y + i / 3 - 1;
      if (IsInside(otherX, otherY) && !g_Cells[otherY][otherX].IsOpen && !g_Cells[otherY][otherX].HasFlag)
      {
        g_Cells[otherY][otherX].IsOpen = true; // so each one is added only once
        pending[count][0] = otherX;
        pending[count++][1] = otherY;
      }
    }
  }
}

static int Count(bool (*matches)(const Cell *cell))
{
  int count = 0;
  for (int i = 0; i < ROWS * COLUMNS; i++)
  {
    count += matches(&g_Cells[i / COLUMNS][i % COLUMNS]);
  }
  return count;
}

static bool IsOpen(const Cell *cell)
{
  return cell->IsOpen;
}

static bool HasFlag(const Cell *cell)
{
  return cell->HasFlag;
}

static void Step(int x, int y)
{
  Cell *cell = &g_Cells[y][x];
  if (g_State > GAME_PLAYING || cell->HasFlag || cell->IsOpen)
  {
    return;
  }
  if (g_State == GAME_NEW)
  {
    PlaceMines(x, y);
    g_State = GAME_PLAYING;
    g_StartTime = GetTime();
  }

  if (cell->HasMine)
  {
    cell->IsOpen = true;
    g_State = GAME_LOST;
    return;
  }
  OpenCell(x, y);
  if (Count(IsOpen) == ROWS * COLUMNS - MINE_COUNT)
  {
    g_State = GAME_WON;
  }
}

static void ToggleFlag(int x, int y)
{
  if (g_State <= GAME_PLAYING && !g_Cells[y][x].IsOpen)
  {
    g_Cells[y][x].HasFlag = !g_Cells[y][x].HasFlag;
  }
}

// ---- Drawing ----

static Rect GetTile(int x, int y)
{
  return (Rect){PADDING + x * TILE, TOP + y * TILE, TILE - GAP, TILE - GAP};
}

static Rect GetNewButton(void)
{
  return (Rect){WIDTH - PADDING - 96, 15, 96, 32};
}

static void DrawCell(int x, int y)
{
  const Cell *cell = &g_Cells[y][x];
  Rect tile = GetTile(x, y);
  int symbolX = tile.X + (tile.Width - SYMBOL_SIZE) / 2, symbolY = tile.Y + (tile.Height - SYMBOL_SIZE) / 2;
  bool showsMine = cell->HasMine && g_State >= GAME_WON;

  if (cell->IsOpen && !cell->HasMine)
  {
    GFX_FillRounded(tile, 3, UI_FIELD);
    if (cell->Neighbors > 0)
    {
      char text[2] = {'0' + cell->Neighbors, '\0'};
      GFX_DrawTextCentered(tile, FONT_BOLD, (cell->Neighbors == 1) ? UI_MUTED : (cell->Neighbors == 2) ? UI_TEXT : UI_STRONG, text);
    }
  }
  else
  {
    GFX_FillRounded(tile, 3, cell->IsOpen ? UI_ERROR : UI_CARD_ACTIVE);
    GFX_DrawOutline(tile, CORNERS_All(3), UI_LINE);
    if (cell->HasFlag)
    {
      SYMBOL_Draw(SYMBOL_FLAG, symbolX, symbolY, (g_State == GAME_LOST && !cell->HasMine) ? UI_MUTED : UI_ERROR);
    }
    else if (showsMine)
    {
      SYMBOL_Draw(SYMBOL_MINE, symbolX, symbolY, UI_STRONG);
    }
  }
  if (x == g_CursorX && y == g_CursorY)
  {
    GFX_DrawOutline(tile, CORNERS_All(3), UI_ACCENT);
  }
}

static void DrawEverything(void)
{
  char text[64];
  int remaining = MINE_COUNT - Count(HasFlag);

  if (g_State == GAME_WON || g_State == GAME_LOST)
  {
    snprintf(text, sizeof(text), (g_State == GAME_WON) ? "You won in %lu seconds" : "That was a mine", g_Seconds);
  }
  else
  {
    snprintf(text, sizeof(text), "%d mines", remaining);
  }
  GFX_DrawText(PADDING + 2, 13, FONT_BOLD, UI_STRONG, text);
  snprintf(text, sizeof(text), "%lu s     Right click, or F: flag", g_Seconds);
  GFX_DrawText(PADDING + 2, 34, FONT_SMALL, UI_MUTED, text);
  CONTROL_DrawButton(GetNewButton(), (g_State >= GAME_WON) ? BUTTON_PRIMARY : BUTTON_NORMAL, "New game");

  for (int y = 0; y < ROWS; y++)
  {
    for (int x = 0; x < COLUMNS; x++)
    {
      DrawCell(x, y);
    }
  }
  ShowWindow();
}

// ---- Input ----

static void OnClick(int x, int y, bool isRight)
{
  g_CursorX = -1;
  if (RECT_Contains(GetNewButton(), x, y))
  {
    Restart();
    return;
  }

  int column = (x - PADDING) / TILE, row = (y - TOP) / TILE;
  if (x < PADDING || y < TOP || !IsInside(column, row))
  {
    return;
  }
  if (isRight)
  {
    ToggleFlag(column, row);
  }
  else
  {
    Step(column, row);
  }
}

// Returns false to quit
static bool OnKey(int key)
{
  key = tolower(key);
  if (key == 'q' || key == KEY_ESCAPE)
  {
    return false;
  }
  if (key == 'n')
  {
    Restart();
    return true;
  }

  g_CursorX = max(g_CursorX, 0);
  switch (key)
  {
  case KEY_LEFT:
    g_CursorX = max(g_CursorX - 1, 0);
    break;
  case KEY_RIGHT:
    g_CursorX = min(g_CursorX + 1, COLUMNS - 1);
    break;
  case KEY_UP:
    g_CursorY = max(g_CursorY - 1, 0);
    break;
  case KEY_DOWN:
    g_CursorY = min(g_CursorY + 1, ROWS - 1);
    break;
  case 'f':
    ToggleFlag(g_CursorX, g_CursorY);
    break;
  case ' ':
  case '\n':
    Step(g_CursorX, g_CursorY);
    break;
  }
  return true;
}

int main(void)
{
  WindowOptions options = {.Title = "Mines", .Width = WIDTH, .Height = HEIGHT};
  if (!CreateWindow(&options))
  {
    printf("This game needs the desktop.\n");
    return 1;
  }

  for (;;)
  {
    WindowEvent event;
    bool isPlaying = g_State == GAME_PLAYING;
    if (ReadEvent(&event, isPlaying ? 1000 : EVENT_WAIT_FOREVER))
    {
      if (event.Kind == EVENT_CLOSE || (event.Kind == EVENT_KEY && !OnKey(event.Value)))
      {
        return 0;
      }
      if (event.Kind == EVENT_CLICK)
      {
        OnClick(event.X, event.Y, event.Value == 1);
      }
    }
    if (isPlaying)
    {
      g_Seconds = (GetTime() - g_StartTime) / 1000;
    }
    DrawEverything();
  }
}
