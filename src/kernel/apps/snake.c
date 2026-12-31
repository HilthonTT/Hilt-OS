#include "snake.h"
#include <core/ctype.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <drivers/console/console.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <stddef.h>
#include <shell/statusbar.h>
#include <stdint.h>
#include <stdio.h>

// Everything fits in the 80x25 text mode. A tile is 2 characters wide, which
// makes it almost a square.
#define BOARD_WIDTH 36
#define BOARD_HEIGHT 20
#define TILE_WIDTH 2
#define MAX_LENGTH (BOARD_WIDTH * BOARD_HEIGHT)
#define INITIAL_LENGTH 4

#define SLOWEST_STEP 120 // milliseconds
#define FASTEST_STEP 50

// Characters in code page 437
#define CHAR_BLOCK '\xDB'
#define CHAR_HORIZONTAL '\xCD'
#define CHAR_VERTICAL '\xBA'
#define CHAR_TOP_LEFT '\xC9'
#define CHAR_TOP_RIGHT '\xBB'
#define CHAR_BOTTOM_LEFT '\xC8'
#define CHAR_BOTTOM_RIGHT '\xBC'

#define STYLE_BORDER CONSOLE_COLOR(COLOR_MUTED, COLOR_BACKGROUND)
#define STYLE_SCORE CONSOLE_COLOR(COLOR_STRONG, COLOR_BACKGROUND)
#define STYLE_HELP CONSOLE_COLOR(COLOR_MUTED, COLOR_BACKGROUND)
#define STYLE_SNAKE CONSOLE_COLOR(COLOR_ACCENT_DARK, COLOR_BACKGROUND)
#define STYLE_HEAD CONSOLE_COLOR(COLOR_ACCENT, COLOR_BACKGROUND)
#define STYLE_FOOD CONSOLE_COLOR(COLOR_ERROR, COLOR_BACKGROUND)

typedef struct
{
  int8_t X, Y;
} Point;

typedef struct
{
  Point Body[MAX_LENGTH]; // the first one is the head
  int Length;
  Point Direction;
  Point Food;
  uint32_t RandomState;
  int OriginX, OriginY; // position of the board on the screen, in characters
} Game;

static bool IsSamePoint(Point a, Point b)
{
  return a.X == b.X && a.Y == b.Y;
}

static uint32_t GetRandom(Game *game, uint32_t limit)
{
  // xorshift
  game->RandomState ^= game->RandomState << 13;
  game->RandomState ^= game->RandomState >> 17;
  game->RandomState ^= game->RandomState << 5;
  return game->RandomState % limit;
}

static void DrawTile(const Game *game, Point position, char c, uint8_t color)
{
  for (int i = 0; i < TILE_WIDTH; i++)
  {
    CONSOLE_SetCell(game->OriginX + position.X * TILE_WIDTH + i, game->OriginY + position.Y, c, color);
  }
}

static unsigned GetScore(const Game *game)
{
  return game->Length - INITIAL_LENGTH;
}

static void DrawScore(const Game *game)
{
  char text[16];
  snprintf(text, sizeof(text), "Score %u", GetScore(game));
  CONSOLE_SetText(game->OriginX, game->OriginY - 2, sizeof(text), text, STYLE_SCORE);
}

static void DrawBoard(const Game *game)
{
  int left = game->OriginX - 1;
  int right = game->OriginX + BOARD_WIDTH * TILE_WIDTH;
  int top = game->OriginY - 1;
  int bottom = game->OriginY + BOARD_HEIGHT;

  for (int x = left + 1; x < right; x++)
  {
    CONSOLE_SetCell(x, top, CHAR_HORIZONTAL, STYLE_BORDER);
    CONSOLE_SetCell(x, bottom, CHAR_HORIZONTAL, STYLE_BORDER);
  }
  for (int y = top + 1; y < bottom; y++)
  {
    CONSOLE_SetCell(left, y, CHAR_VERTICAL, STYLE_BORDER);
    CONSOLE_SetCell(right, y, CHAR_VERTICAL, STYLE_BORDER);
  }
  CONSOLE_SetCell(left, top, CHAR_TOP_LEFT, STYLE_BORDER);
  CONSOLE_SetCell(right, top, CHAR_TOP_RIGHT, STYLE_BORDER);
  CONSOLE_SetCell(left, bottom, CHAR_BOTTOM_LEFT, STYLE_BORDER);
  CONSOLE_SetCell(right, bottom, CHAR_BOTTOM_RIGHT, STYLE_BORDER);

  static const char help[] = "Arrow keys or WASD to move, Q to quit";
  int helpWidth = sizeof(help) - 1;
  CONSOLE_SetText(right - helpWidth, game->OriginY - 2, helpWidth, help, STYLE_HELP);
  DrawScore(game);

  for (int i = 0; i < game->Length; i++)
  {
    DrawTile(game, game->Body[i], CHAR_BLOCK, (i == 0) ? STYLE_HEAD : STYLE_SNAKE);
  }
}

// Ignores the last ignoredTail parts of the snake
static bool IsOnSnake(const Game *game, Point position, int ignoredTail)
{
  for (int i = 0; i < game->Length - ignoredTail; i++)
  {
    if (IsSamePoint(game->Body[i], position))
    {
      return true;
    }
  }
  return false;
}

static void PlaceFood(Game *game)
{
  do
  {
    game->Food.X = GetRandom(game, BOARD_WIDTH);
    game->Food.Y = GetRandom(game, BOARD_HEIGHT);
  } while (IsOnSnake(game, game->Food, 0));

  DrawTile(game, game->Food, CHAR_BLOCK, STYLE_FOOD);
}

static void Initialize(Game *game)
{
  const ConsoleDriver *console = CONSOLE_GetDriver();

  game->OriginX = (console->Width - BOARD_WIDTH * TILE_WIDTH) / 2;
  game->OriginY = (console->Height - BOARD_HEIGHT - 3) / 2 + 2;
  game->RandomState = (uint32_t)PIT_GetMilliseconds() | 1; // must not be 0
  game->Direction = (Point){1, 0};
  game->Length = INITIAL_LENGTH;
  for (int i = 0; i < game->Length; i++)
  {
    game->Body[i] = (Point){BOARD_WIDTH / 2 - i, BOARD_HEIGHT / 2};
  }
}

// Returns the direction for a key, or the current one if it isn't valid
static Point GetNewDirection(const Game *game, int key)
{
  Point direction;

  switch (key)
  {
  case KEY_UP:
  case 'w':
    direction = (Point){0, -1};
    break;
  case KEY_DOWN:
  case 's':
    direction = (Point){0, 1};
    break;
  case KEY_LEFT:
  case 'a':
    direction = (Point){-1, 0};
    break;
  case KEY_RIGHT:
  case 'd':
    direction = (Point){1, 0};
    break;
  default:
    return game->Direction;
  }

  // the snake can't turn back
  bool isOpposite = direction.X == -game->Direction.X && direction.Y == -game->Direction.Y;
  return isOpposite ? game->Direction : direction;
}

// Moves the snake by one tile. False if it hit something.
static bool Step(Game *game)
{
  Point oldHead = game->Body[0];
  Point tail = game->Body[game->Length - 1];
  Point head = {oldHead.X + game->Direction.X, oldHead.Y + game->Direction.Y};
  bool isEating = IsSamePoint(head, game->Food);

  // the tail is moving out of the way, unless the snake is growing
  if (head.X < 0 || head.X >= BOARD_WIDTH || head.Y < 0 || head.Y >= BOARD_HEIGHT ||
      IsOnSnake(game, head, isEating ? 0 : 1))
  {
    return false;
  }

  if (isEating)
  {
    game->Length++;
  }
  else
  {
    DrawTile(game, tail, ' ', STYLE_SNAKE);
  }

  memmove(&game->Body[1], &game->Body[0], (game->Length - 1) * sizeof(game->Body[0]));
  game->Body[0] = head;
  DrawTile(game, oldHead, CHAR_BLOCK, STYLE_SNAKE);
  DrawTile(game, head, CHAR_BLOCK, STYLE_HEAD);

  if (isEating)
  {
    DrawScore(game);
    if (game->Length == MAX_LENGTH)
    {
      return false; // no space left: you won!
    }
    PlaceFood(game);
  }

  return true;
}

unsigned SNAKE_Run(void)
{
  static Game game;

  CONSOLE_ShowCursor(false);
  CONSOLE_Clear();
  Initialize(&game);
  DrawBoard(&game);
  PlaceFood(&game);

  do
  {
    STATUSBAR_Update();
    int stepTime = SLOWEST_STEP - 2 * (int)GetScore(&game);
    PIT_Sleep(max(stepTime, FASTEST_STEP));

    // One turn per step, otherwise two quick turns could make the snake go back
    // into itself. The other keys stay in the keyboard buffer.
    int key = tolower(KEYBOARD_TryReadKey()); // Caps Lock doesn't matter
    if (key == 'q' || key == KEY_ESCAPE || key == KEY_CTRL('c'))
    {
      break;
    }
    game.Direction = GetNewDirection(&game, key);
  } while (Step(&game));

  CONSOLE_Clear();
  CONSOLE_ShowCursor(true);
  return GetScore(&game);
}
