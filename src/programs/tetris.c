#include <hilt.h>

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
static int g_OriginX, g_OriginY;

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

// Cells are two characters wide, which makes them almost square
static void DrawCell(int x, int y, char c, Color color)
{
  Draw(g_OriginX + 2 * x, g_OriginY + y, c, color);
  Draw(g_OriginX + 2 * x + 1, g_OriginY + y, c, color);
}

static void DrawGame(void)
{
  Piece ghost = g_Piece; // where it would land
  while (Fits(&ghost))
  {
    ghost.Y++;
  }
  ghost.Y--;

  for (int y = 0; y < BOARD_HEIGHT; y++)
  {
    for (int x = 0; x < BOARD_WIDTH; x++)
    {
      int px = x - g_Piece.X;
      int py = y - g_Piece.Y;
      int gy = y - ghost.Y;
      bool inside = px >= 0 && px < PIECE_SIZE;

      if (g_Board[y][x])
      {
        DrawCell(x, y, BLOCK, g_Colors[g_Board[y][x] - 1]);
      }
      else if (inside && py >= 0 && py < PIECE_SIZE && HasBlock(&g_Piece, px, py))
      {
        DrawCell(x, y, BLOCK, g_Colors[g_Piece.Kind]);
      }
      else if (inside && gy >= 0 && gy < PIECE_SIZE && HasBlock(&ghost, px, gy))
      {
        DrawCell(x, y, '\xB0', COLOR_MUTED);
      }
      else
      {
        DrawCell(x, y, ' ', COLOR_TEXT);
      }
    }
  }

  Piece next = {g_NextKind, 0, 0, 0};
  for (int i = 0; i < PIECE_SIZE * PIECE_SIZE; i++)
  {
    int x = i % PIECE_SIZE;
    int y = i / PIECE_SIZE;
    DrawCell(BOARD_WIDTH + 2 + x, 2 + y, HasBlock(&next, x, y) ? BLOCK : ' ', g_Colors[g_NextKind]);
  }
}

static void DrawNumber(int y, const char *label, int number)
{
  char text[8] = "       ";
  int position = sizeof(text) - 2;
  do
  {
    text[position--] = '0' + number % 10;
    number /= 10;
  } while (number > 0 && position >= 0);

  int x = g_OriginX + 2 * BOARD_WIDTH + 4;
  DrawString(x, g_OriginY + y, label, COLOR_MUTED);
  DrawString(x + 6, g_OriginY + y, text, COLOR_STRONG);
}

static void DrawFrame(void)
{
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

static bool Play(void)
{
  uint32_t nextFall = 0;

  for (;;)
  {
    int level = 1 + g_Lines / LINES_PER_LEVEL;
    DrawGame();
    DrawNumber(8, "Score", g_Score);
    DrawNumber(9, "Lines", g_Lines);
    DrawNumber(10, "Level", level);

    int key;
    while ((key = TryReadKey()) == KEY_NONE && GetTime() < nextFall)
    {
      Sleep(5);
    }

    switch (key)
    {
    case 'q':
    case KEY_ESCAPE:
      return true;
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
      nextFall = GetTime() + max(80, 600 - 60 * level);
      if (!TryMove(0, 1, 0) && !Land())
      {
        return false;
      }
    }
  }
}

int main(void)
{
  int width, height;
  GetScreenSize(&width, &height);
  g_OriginX = (width - 2 * BOARD_WIDTH - 24) / 2;
  g_OriginY = (height - BOARD_HEIGHT - 1) / 2;

  ClearScreen();
  DrawFrame();
  g_NextKind = Random(PIECE_COUNT);
  StartPiece();
  bool quit = Play();

  ClearScreen();
  printf("%s Your score: %d, with %d lines\n", quit ? "Bye!" : "Game over!", g_Score, g_Lines);
  return 0;
}
