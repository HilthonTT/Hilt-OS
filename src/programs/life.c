#include <hilt.h>

// Conway's Game of Life, on a board without borders

#define MAX_WIDTH 256
#define MAX_HEIGHT 128
#define FRAME_TIME 80 // milliseconds

static uint8_t g_Cells[MAX_HEIGHT][MAX_WIDTH]; // how many generations they lived, up to 255
static uint8_t g_Next[MAX_HEIGHT][MAX_WIDTH];
static int g_Width, g_Height;

static void Randomize(void)
{
  for (int y = 0; y < g_Height; y++)
  {
    for (int x = 0; x < g_Width; x++)
    {
      g_Cells[y][x] = Random(4) == 0;
    }
  }
}

static int CountNeighbours(int x, int y)
{
  int count = 0;
  for (int dy = -1; dy <= 1; dy++)
  {
    for (int dx = -1; dx <= 1; dx++)
    {
      int neighbourX = (x + dx + g_Width) % g_Width;
      int neighbourY = (y + dy + g_Height) % g_Height;
      count += (dx != 0 || dy != 0) && g_Cells[neighbourY][neighbourX] > 0;
    }
  }
  return count;
}

static void DrawBoard(void)
{
  for (int y = 0; y < g_Height; y++)
  {
    for (int x = 0; x < g_Width; x++)
    {
      uint8_t age = g_Cells[y][x];
      Color color = (age < 2) ? COLOR_STRONG : (age < 6) ? COLOR_ACCENT : COLOR_ACCENT_DARK;
      Draw(x, y, age ? '\xFE' : ' ', color);
    }
  }
}

static void Step(void)
{
  for (int y = 0; y < g_Height; y++)
  {
    for (int x = 0; x < g_Width; x++)
    {
      int neighbours = CountNeighbours(x, y);
      uint8_t age = g_Cells[y][x];
      bool lives = neighbours == 3 || (age > 0 && neighbours == 2);
      g_Next[y][x] = lives ? min(age + 1, 255) : 0;
    }
  }
  memcpy(g_Cells, g_Next, sizeof(g_Cells));
}

int main(void)
{
  GetScreenSize(&g_Width, &g_Height);
  g_Width = min(g_Width, MAX_WIDTH);
  g_Height = min(g_Height - 1, MAX_HEIGHT);

  ClearScreen();
  DrawString(1, g_Height, "Space: start again    Q: quit", COLOR_MUTED);
  Randomize();

  for (;;)
  {
    int key = tolower(TryReadKey());
    if (key == 'q' || key == KEY_ESCAPE)
    {
      break;
    }
    if (key == ' ')
    {
      Randomize();
    }
    DrawBoard();
    Step();
    Sleep(FRAME_TIME);
  }

  ClearScreen();
  return 0;
}
