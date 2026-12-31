#include <hilt.h>
#include <window.h>

// Has its own window on the desktop. Without one, it uses the whole console.

#define BOARD_WIDTH 10
#define BOARD_HEIGHT 20
#define PIECE_SIZE 4
#define PIECE_COUNT 7
#define LINES_PER_LEVEL 10
#define BLOCK '\xDB'

// 4x4 cells for each of the 4 rotations, one bit per cell, starting at the top left
static const uint16_t g_Pieces[PIECE_COUNT][4] = {
    {0x0F00, 0x2222, 0x00F0, 0x4444}, // I
    {0x6600, 0x6600, 0x6600, 0x6600}, // O
    {0x4E00, 0x4640, 0x0E40, 0x4C40}, // T
    {0x6C00, 0x4620, 0x06C0, 0x8C40}, // S
    {0xC600, 0x2640, 0x0C60, 0x4C80}, // Z
    {0x8E00, 0x6440, 0x0E20, 0x44C0}, // J
    {0x2E00, 0x4460, 0x0E80, 0xC440}, // L
};

static const Color g_Colors[PIECE_COUNT] = {
    COLOR_STRONG, COLOR_ACCENT, COLOR_HIGHLIGHT, COLOR_TEXT, COLOR_ERROR, COLOR_ACCENT_DARK, COLOR_MUTED};

typedef struct
{
  int Kind, Rotation, X, Y;
} Piece;

static uint8_t g_Board[BOARD_HEIGHT][BOARD_WIDTH]; // 0 is empty, otherwise kind + 1
static Piece g_Piece;
static int g_NextKind;
static int g_Score = 0, g_Lines = 0;

static bool HasBlock(const Piece *piece, int x, int y)
{
  return g_Pieces[piece->Kind][piece->Rotation] & (0x8000 >> (y * PIECE_SIZE + x));
}

static bool Fits(const Piece *piece)
{
  for (int i = 0; i < PIECE_SIZE * PIECE_SIZE; i++)
  {
    int x = piece->X + i % PIECE_SIZE;
    int y = piece->Y + i / PIECE_SIZE;
    if (HasBlock(piece, i % PIECE_SIZE, i / PIECE_SIZE) &&
        (x < 0 || x >= BOARD_WIDTH || y >= BOARD_HEIGHT || (y >= 0 && g_Board[y][x])))
    {
      return false;
    }
  }
  return true;
}

static bool TryMove(int dx, int dy, int rotation)
{
  Piece moved = g_Piece;
  moved.X += dx;
  moved.Y += dy;
  moved.Rotation = (moved.Rotation + rotation) % 4;
  if (!Fits(&moved))
  {
    return false;
  }
  g_Piece = moved;
  return true;
}

// ---- What is on the board ----

typedef enum
{
  CELL_EMPTY,
  CELL_BLOCK,
  CELL_GHOST, // where the piece would land
} CellKind;

typedef struct
{
  CellKind Kind;
  int Piece; // which one the block belongs to
} Cell;

static bool IsPieceAt(const Piece *piece, int x, int y)
{
  x -= piece->X;
  y -= piece->Y;
  return x >= 0 && x < PIECE_SIZE && y >= 0 && y < PIECE_SIZE && HasBlock(piece, x, y);
}

static Piece GetGhost(void)
{
  Piece ghost = g_Piece;
  while (Fits(&ghost))
  {
    ghost.Y++;
  }
  ghost.Y--;
  return ghost;
}

static Cell GetCell(const Piece *ghost, int x, int y)
{
  if (g_Board[y][x])
  {
    return (Cell){CELL_BLOCK, g_Board[y][x] - 1};
  }
  if (IsPieceAt(&g_Piece, x, y))
  {
    return (Cell){CELL_BLOCK, g_Piece.Kind};
  }
  return (Cell){IsPieceAt(ghost, x, y) ? CELL_GHOST : CELL_EMPTY, g_Piece.Kind};
}

static int GetLevel(void)
{
  return 1 + g_Lines / LINES_PER_LEVEL;
}

// ---- In a window ----

#define TILE 24 // pixels
#define PADDING 20
#define TOP 20 // of the board
#define PANEL_X (PADDING + BOARD_WIDTH * TILE + 20)
#define PANEL_WIDTH 136
#define WINDOW_WIDTH (PANEL_X + PANEL_WIDTH + PADDING)
#define WINDOW_HEIGHT (TOP + BOARD_HEIGHT * TILE + PADDING)

static const uint32_t g_WindowColors[PIECE_COUNT] = {
    0xFFF4F4F6, 0xFFC4C4CB, 0xFF9C9CA5, 0xFFDCDCE1, 0xFF7F7F88, 0xFF64646C, 0xFFB0B0B8};

static bool g_HasWindow = false;

static void DrawTile(int x, int y, uint32_t color)
{
  Rect rect = {x + 1, y + 1, TILE - 2, TILE - 2};
  GFX_FillRounded(rect, 3, color);
  GFX_DrawOutline(rect, CORNERS_All(3), 0x30000000);
}

static void DrawBox(int y, const char *label, int number)
{
  char text[16];
  Rect rect = {PANEL_X, TOP + y, PANEL_WIDTH, 58};
  snprintf(text, sizeof(text), "%d", number);
  CONTROL_DrawCard(rect, true, true);
  GFX_DrawText(PANEL_X + 14, rect.Y + 9, FONT_SMALL, UI_MUTED, label);
  GFX_DrawTextRight(PANEL_X + PANEL_WIDTH - 14, rect.Y + 25, FONT_TITLE, UI_STRONG, text);
}

static void DrawWindow(bool isOver)
{
  Rect board = {PADDING, TOP, BOARD_WIDTH * TILE, BOARD_HEIGHT * TILE};
  Piece ghost = GetGhost();
  Piece next = {g_NextKind, 0, 0, 0};

  GFX_FillRounded(RECT_Grow(board, 4), CONTROL_RADIUS, UI_FIELD);
  GFX_DrawOutline(RECT_Grow(board, 4), CORNERS_All(CONTROL_RADIUS), UI_LINE);
  for (int y = 0; y < BOARD_HEIGHT; y++)
  {
    for (int x = 0; x < BOARD_WIDTH; x++)
    {
      Cell cell = GetCell(&ghost, x, y);
      int left = board.X + x * TILE;
      if (cell.Kind == CELL_BLOCK)
      {
        DrawTile(left, board.Y + y * TILE, g_WindowColors[cell.Piece]);
      }
      else if (cell.Kind == CELL_GHOST)
      {
        GFX_DrawOutline((Rect){left + 2, board.Y + y * TILE + 2, TILE - 4, TILE - 4}, CORNERS_All(3), UI_MUTED);
      }
    }
  }

  CONTROL_DrawCard((Rect){PANEL_X, TOP, PANEL_WIDTH, 112}, true, true);
  GFX_DrawText(PANEL_X + 14, TOP + 9, FONT_SMALL, UI_MUTED, "Next");
  for (int i = 0; i < PIECE_SIZE * PIECE_SIZE; i++)
  {
    if (HasBlock(&next, i % PIECE_SIZE, i / PIECE_SIZE))
    {
      DrawTile(PANEL_X + (PANEL_WIDTH - PIECE_SIZE * TILE) / 2 + i % PIECE_SIZE * TILE, TOP + 34 + i / PIECE_SIZE * TILE,
               g_WindowColors[g_NextKind]);
    }
  }
  DrawBox(122, "Score", g_Score);
  DrawBox(190, "Lines", g_Lines);
  DrawBox(258, "Level", GetLevel());

  static const char *const help[][2] = {{"Left, right", "move"}, {"Up", "turn"}, {"Down", "faster"}, {"Space", "drop"}, {"Q", "quit"}};
  for (int i = 0; i < (int)SIZE(help); i++)
  {
    GFX_DrawText(PANEL_X + 14, TOP + 346 + i * 22, FONT_SMALL, UI_TEXT, help[i][0]);
    GFX_DrawTextRight(PANEL_X + PANEL_WIDTH - 14, TOP + 346 + i * 22, FONT_SMALL, UI_MUTED, help[i][1]);
  }

  if (isOver)
  {
    Rect message = {board.X + 20, TOP + 180, board.Width - 40, 110};
    GFX_FillRounded(RECT_Grow(board, 4), CONTROL_RADIUS, 0x90000000);
    GFX_FillRounded(message, WINDOW_RADIUS, UI_PLATE);
    GFX_DrawOutline(message, CORNERS_All(WINDOW_RADIUS), UI_LINE);
    GFX_DrawTextCentered((Rect){message.X, message.Y + 20, message.Width, 28}, FONT_TITLE, UI_STRONG, "Game over");
    GFX_DrawTextCentered((Rect){message.X, message.Y + 62, message.Width, 20}, FONT_SMALL, UI_MUTED, "Enter: play again");
  }
  ShowWindow();
}

// ---- On the console ----

static int g_OriginX, g_OriginY;

// Cells are two characters wide, which makes them almost square
static void DrawConsoleCell(int x, int y, char c, Color color)
{
  Draw(g_OriginX + 2 * x, g_OriginY + y, c, color);
  Draw(g_OriginX + 2 * x + 1, g_OriginY + y, c, color);
}

static void DrawNumber(int y, const char *label, int number)
{
  char text[8];
  int x = g_OriginX + 2 * BOARD_WIDTH + 4;
  snprintf(text, sizeof(text), "%7d", number);
  DrawString(x, g_OriginY + y, label, COLOR_MUTED);
  DrawString(x + 6, g_OriginY + y, text, COLOR_STRONG);
}

static void DrawConsole(void)
{
  Piece ghost = GetGhost();
  Piece next = {g_NextKind, 0, 0, 0};

  for (int y = 0; y < BOARD_HEIGHT; y++)
  {
    for (int x = 0; x < BOARD_WIDTH; x++)
    {
      Cell cell = GetCell(&ghost, x, y);
      char c = (cell.Kind == CELL_BLOCK) ? BLOCK : (cell.Kind == CELL_GHOST) ? '\xB0' : ' ';
      DrawConsoleCell(x, y, c, (cell.Kind == CELL_BLOCK) ? g_Colors[cell.Piece] : COLOR_MUTED);
    }
  }
  for (int i = 0; i < PIECE_SIZE * PIECE_SIZE; i++)
  {
    int x = i % PIECE_SIZE;
    int y = i / PIECE_SIZE;
    DrawConsoleCell(BOARD_WIDTH + 2 + x, 2 + y, HasBlock(&next, x, y) ? BLOCK : ' ', g_Colors[g_NextKind]);
  }
  DrawNumber(8, "Score", g_Score);
  DrawNumber(9, "Lines", g_Lines);
  DrawNumber(10, "Level", GetLevel());
}

static void StartConsole(void)
{
  int width, height;
  GetScreenSize(&width, &height);
  g_OriginX = (width - 2 * BOARD_WIDTH - 24) / 2;
  g_OriginY = (height - BOARD_HEIGHT - 1) / 2;
  ClearScreen();

  int right = g_OriginX + 2 * BOARD_WIDTH;
  int bottom = g_OriginY + BOARD_HEIGHT;

  for (int y = g_OriginY; y < bottom; y++)
  {
    Draw(g_OriginX - 1, y, '\xB3', COLOR_MUTED);
    Draw(right, y, '\xB3', COLOR_MUTED);
  }
  for (int x = g_OriginX; x < right; x++)
  {
    Draw(x, bottom, '\xC4', COLOR_MUTED);
  }
  Draw(g_OriginX - 1, bottom, '\xC0', COLOR_MUTED);
  Draw(right, bottom, '\xD9', COLOR_MUTED);

  DrawString(right + 4, g_OriginY, "Next", COLOR_MUTED);
  static const char *const help[] = {"Left, right  move", "Up           turn", "Down         faster",
                                     "Space        drop", "Q            quit"};
  for (size_t i = 0; i < SIZE(help); i++)
  {
    DrawString(right + 4, g_OriginY + 14 + i, help[i], COLOR_MUTED);
  }
}

// ---- For both ----

static void DrawGame(void)
{
  if (g_HasWindow)
  {
    DrawWindow(false);
  }
  else
  {
    DrawConsole();
  }
}

// Waits for a key. KEY_NONE if the time ends before.
static int WaitForKey(uint32_t milliseconds)
{
  uint32_t end = GetTime() + milliseconds;

  for (;;)
  {
    uint32_t now = GetTime();
    uint32_t remaining = (end > now) ? end - now : 0;

    if (g_HasWindow)
    {
      WindowEvent event;
      if (!ReadEvent(&event, remaining))
      {
        return KEY_NONE;
      }
      if (event.Kind == EVENT_CLOSE)
      {
        return KEY_ESCAPE;
      }
      if (event.Kind == EVENT_KEY)
      {
        return tolower(event.Value);
      }
    }
    else
    {
      int key = tolower(TryReadKey());
      if (key != KEY_NONE || remaining == 0)
      {
        return key;
      }
      Sleep(min(remaining, 5u));
    }
  }
}

// ---- The game ----

static bool StartPiece(void)
{
  g_Piece = (Piece){g_NextKind, 0, (BOARD_WIDTH - PIECE_SIZE) / 2, 0};
  g_NextKind = Random(PIECE_COUNT);
  return Fits(&g_Piece);
}

static void RemoveFullLines(void)
{
  static const int points[] = {0, 100, 300, 500, 800};
  int removed = 0;

  for (int y = BOARD_HEIGHT - 1; y >= 0; y--)
  {
    bool full = true;
    for (int x = 0; x < BOARD_WIDTH; x++)
    {
      full = full && g_Board[y][x];
    }

    if (full)
    {
      removed++;
    }
    else if (removed > 0)
    {
      memcpy(g_Board[y + removed], g_Board[y], BOARD_WIDTH);
    }
  }
  memset(g_Board, 0, removed * BOARD_WIDTH);

  g_Score += points[removed] * (1 + g_Lines / LINES_PER_LEVEL);
  g_Lines += removed;
}

// Returns false when the next piece doesn't fit
static bool Land(void)
{
  for (int i = 0; i < PIECE_SIZE * PIECE_SIZE; i++)
  {
    int y = g_Piece.Y + i / PIECE_SIZE;
    if (HasBlock(&g_Piece, i % PIECE_SIZE, i / PIECE_SIZE) && y >= 0)
    {
      g_Board[y][g_Piece.X + i % PIECE_SIZE] = g_Piece.Kind + 1;
    }
  }
  RemoveFullLines();
  return StartPiece();
}

// Returns false if the user wants to quit
static bool Play(void)
{
  uint32_t nextFall = 0;

  for (;;)
  {
    DrawGame();

    uint32_t now = GetTime();
    switch (WaitForKey((nextFall > now) ? nextFall - now : 0))
    {
    case 'q':
    case KEY_ESCAPE:
      return false;
    case KEY_LEFT:
      TryMove(-1, 0, 0);
      break;
    case KEY_RIGHT:
      TryMove(1, 0, 0);
      break;
    case KEY_UP:
      // next to a wall, move it away
      if (!TryMove(0, 0, 1) && !TryMove(-1, 0, 1))
      {
        TryMove(1, 0, 1);
      }
      break;
    case KEY_DOWN:
      nextFall = 0;
      break;
    case ' ':
      while (TryMove(0, 1, 0))
      {
        g_Score += 2;
      }
      nextFall = 0;
      break;
    }

    if (GetTime() >= nextFall)
    {
      nextFall = GetTime() + max(80, 600 - 60 * GetLevel());
      if (!TryMove(0, 1, 0) && !Land())
      {
        return true;
      }
    }
  }
}

static void Restart(void)
{
  memset(g_Board, 0, sizeof(g_Board));
  g_Score = 0;
  g_Lines = 0;
  g_NextKind = Random(PIECE_COUNT);
  StartPiece();
}

static void PlayInWindow(void)
{
  while (Play())
  {
    int key;
    do
    {
      DrawWindow(true); // again and again, because the colors can change
      key = WaitForKey(1000);
      if (key == 'q' || key == KEY_ESCAPE)
      {
        return;
      }
    } while (key != '\n');
    Restart();
  }
}

int main(void)
{
  WindowOptions options = {.Title = "Tetris", .Width = WINDOW_WIDTH, .Height = WINDOW_HEIGHT};
  g_HasWindow = CreateWindow(&options);
  Restart();

  if (g_HasWindow)
  {
    PlayInWindow();
    return 0;
  }

  StartConsole();
  bool isOver = Play();
  ClearScreen();
  printf("%s Your score: %d, with %d lines\n", isOver ? "Game over!" : "Bye!", g_Score, g_Lines);
  return 0;
}
