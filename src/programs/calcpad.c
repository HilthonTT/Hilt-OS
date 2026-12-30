#include <hilt.h>
#include <shell/calculator.h>
#include <window.h>

// A calculator, in a window

#define COLUMNS 4
#define ROWS 5
#define BUTTON_SIZE 60
#define GAP 8
#define PADDING 18
#define DISPLAY_HEIGHT 84
#define WIDTH (2 * PADDING + COLUMNS * (BUTTON_SIZE + GAP) - GAP)
#define HEIGHT (DISPLAY_HEIGHT + ROWS * (BUTTON_SIZE + GAP) - GAP + PADDING)
#define MAX_LENGTH 24

static const char g_Keys[ROWS][COLUMNS + 1] = {"C()/", "789*", "456-", "123+", "0%<="};

static char g_Expression[MAX_LENGTH + 1] = "";
static char g_Result[32] = "0";
static bool g_IsError = false;
static bool g_IsFinished = false; // the next digit starts a new calculation

static Rect GetButton(int column, int row)
{
  return (Rect){PADDING + column * (BUTTON_SIZE + GAP), DISPLAY_HEIGHT + row * (BUTTON_SIZE + GAP), BUTTON_SIZE, BUTTON_SIZE};
}

static void DrawEverything(void)
{
  int right = WIDTH - PADDING - 4;

  GFX_DrawTextRight(right, 10, FONT_NORMAL, UI_MUTED, g_Expression);
  GFX_DrawTextRight(right, 32, g_IsError ? FONT_BOLD : FONT_HUGE, g_IsError ? UI_ERROR : UI_STRONG, g_Result);

  for (int row = 0; row < ROWS; row++)
  {
    for (int column = 0; column < COLUMNS; column++)
    {
      char key = g_Keys[row][column];
      Rect button = GetButton(column, row);

      if (key == '=')
      {
        GFX_FillGradient(button, CORNERS_All(BUTTON_SIZE / 2), UI_ACCENT, UI_ACCENT_DARK);
      }
      else
      {
        bool isNumber = key >= '0' && key <= '9';
        GFX_FillGradient(button, CORNERS_All(BUTTON_SIZE / 2), isNumber ? 0x34FFFFFF : 0x1AFFFFFF, isNumber ? 0x20FFFFFF : 0x0EFFFFFF);
        GFX_DrawOutline(button, CORNERS_All(BUTTON_SIZE / 2), 0x16FFFFFF);
      }

      if (key == '<') // delete
      {
        SYMBOL_Draw(SYMBOL_BACKSPACE, button.X + (BUTTON_SIZE - SYMBOL_SIZE) / 2,
                    button.Y + (BUTTON_SIZE - SYMBOL_SIZE) / 2, UI_ACCENT);
        continue;
      }
      char text[2] = {key, '\0'};
      bool isDigit = key >= '0' && key <= '9';
      GFX_DrawTextCentered(button, FONT_TITLE, (isDigit || key == '=') ? UI_STRONG : UI_ACCENT, text);
    }
  }
}

static void Calculate(void)
{
  long long value;
  const char *error = CALCULATOR_Evaluate(g_Expression, &value);

  g_IsError = error != NULL;
  if (g_IsError)
  {
    snprintf(g_Result, sizeof(g_Result), "%s", error);
  }
  else
  {
    snprintf(g_Result, sizeof(g_Result), "%lld", value);
  }
  g_IsFinished = true;
}

static void Press(char key)
{
  size_t length = strlen(g_Expression);

  if (key == '=')
  {
    if (length > 0)
    {
      Calculate();
    }
  }
  else if (key == 'C')
  {
    g_Expression[0] = '\0';
    strcpy(g_Result, "0");
    g_IsError = false;
    g_IsFinished = false;
  }
  else if (key == '<')
  {
    g_IsFinished = false;
    if (length > 0)
    {
      g_Expression[length - 1] = '\0';
    }
  }
  else
  {
    if (g_IsFinished)
    {
      // an operator continues with the result, if it fits
      bool isOperator = strchr("+-*/%", key) != NULL;
      bool continues = isOperator && !g_IsError && strlen(g_Result) < MAX_LENGTH;
      strcpy(g_Expression, continues ? g_Result : "");
      length = strlen(g_Expression);
      g_IsFinished = false;
    }
    if (length < MAX_LENGTH)
    {
      g_Expression[length] = key;
      g_Expression[length + 1] = '\0';
    }
  }
}

static void OnClick(int x, int y)
{
  for (int row = 0; row < ROWS; row++)
  {
    for (int column = 0; column < COLUMNS; column++)
    {
      if (RECT_Contains(GetButton(column, row), x, y))
      {
        Press(g_Keys[row][column]);
      }
    }
  }
}

static void OnKey(int key)
{
  switch (key)
  {
  case '\n':
    Press('=');
    break;
  case '\b':
    Press('<');
    break;
  case KEY_ESCAPE:
  case 'c':
    Press('C');
    break;
  default:
    if (key > ' ' && key < 127 && strchr("0123456789+-*/%()=", key) != NULL)
    {
      Press(key);
    }
    break;
  }
}

int main(void)
{
  WindowOptions options = {.Title = "Calculator", .Width = WIDTH, .Height = HEIGHT};
  if (!CreateWindow(&options))
  {
    printf("The calculator needs the desktop. Here you can use calc, for example: calc 2 * 21\n");
    return 1;
  }

  WindowEvent event;
  while (ReadEvent(&event, EVENT_WAIT_FOREVER) && event.Kind != EVENT_CLOSE)
  {
    if (event.Kind == EVENT_CLICK)
    {
      OnClick(event.X, event.Y);
    }
    else if (event.Kind == EVENT_KEY)
    {
      OnKey(event.Value);
    }
    DrawEverything();
    ShowWindow();
  }
  return 0;
}
