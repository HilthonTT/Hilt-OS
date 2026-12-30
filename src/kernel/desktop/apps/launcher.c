#include "../desktop.h"
#include "../icons.h"
#include "../manager.h"
#include "../program.h"
#include "../themes.h"
#include "apps.h"
#include <core/arrays.h>
#include <core/ctype.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/keyboard.h>
#include <fs/filesystem.h>
#include <shell/calculator.h>
#include <shell/shell.h>
#include <stddef.h>
#include <stdio.h>
#include <version.h>

// The start menu: all the applications and, after writing something, a search in
// applications, actions and files. It also calculates, and runs commands.

#define WIDTH 600
#define HEIGHT 500
#define PADDING 24
#define SEARCH_HEIGHT 40
#define SEARCH_Y 20
#define LIST_Y 104
#define FOOTER_HEIGHT 56

#define COLUMNS 5
#define ITEM_WIDTH ((WIDTH - 2 * PADDING) / COLUMNS)
#define ITEM_HEIGHT 106

#define ROW_HEIGHT 40
#define MAX_RESULTS 8
#define MAX_QUERY 48
#define MAX_FILES 200
#define MAX_FILE_PATH 80 // longer ones can't be found

static const struct
{
  const char *Label;
  IconId Icon;
  Window *Window;      // only one of these isn't NULL
  const char *Program; // it has its own window
  const char *Command; // for the terminal
} g_Apps[] = {
    {"Terminal", ICON_TERMINAL, &g_TerminalWindow, NULL, NULL},
    {"Files", ICON_FILES, &g_FilesWindow, NULL, NULL},
    {"Notes", ICON_NOTES, NULL, NOTES_PATH, NULL},
    {"Pictures", ICON_PICTURES, &g_PicturesWindow, NULL, NULL},
    {"Paint", ICON_PAINT, &g_PaintWindow, NULL, NULL},
    {"Monitor", ICON_MONITOR, &g_MonitorWindow, NULL, NULL},
    {"Calculator", ICON_CALCULATOR, NULL, CALCULATOR_PATH, NULL},
    {"Settings", ICON_SETTINGS, &g_SettingsWindow, NULL, NULL},
    {"Tetris", ICON_TETRIS, NULL, TETRIS_PATH, NULL},
    {"Mines", ICON_MINES, NULL, MINES_PATH, NULL},
    {"Snake", ICON_SNAKE, NULL, NULL, "snake"},
    {"Life", ICON_LIFE, NULL, NULL, "life"},
    {"BASIC", ICON_BASIC, NULL, NULL, "basic"},
    {"Guess", ICON_GUESS, NULL, NULL, "basic /basic/guess.bas"},
    {"Gradient", ICON_GRADIENT, NULL, NULL, "gradient"},
};

// ---- Actions ----

static void SetBlack(void) { DESKTOP_SetTheme(0); }
static void SetGraphite(void) { DESKTOP_SetTheme(1); }
static void SetLight(void) { DESKTOP_SetTheme(2); }
static void OpenPower(void) { WINDOW_Open(&g_PowerWindow); }

static const struct
{
  const char *Label;
  SymbolId Symbol;
  void (*Execute)(void);
} g_Actions[] = {
    {"Theme: black", SYMBOL_THEME, SetBlack},
    {"Theme: graphite", SYMBOL_THEME, SetGraphite},
    {"Theme: light", SYMBOL_THEME, SetLight},
    {"Take a screenshot", SYMBOL_CAMERA, DESKTOP_TakeScreenshot},
    {"Tile the windows", SYMBOL_TILES, WINDOWS_TileAll},
    {"Restart or shut down", SYMBOL_POWER, OpenPower},
};

// ---- State ----

typedef enum
{
  RESULT_APP,
  RESULT_ACTION,
  RESULT_FILE,
  RESULT_NUMBER,
  RESULT_COMMAND,
} ResultKind;

typedef struct
{
  ResultKind Kind;
  int Index;
} Result;

static char g_Query[MAX_QUERY + 1];
static char g_Number[32];
static Result g_Results[MAX_RESULTS];
static int g_ResultCount = 0;
static int g_Selected = 0;

// Every file, in the order in which they are found; a directory is before its files
static struct
{
  char Path[MAX_FILE_PATH];
  bool IsDirectory;
} g_Files[MAX_FILES];
static int g_FileCount = 0;

static void Draw(Window *window, Rect content);
static void OnOpen(Window *window);
static void OnClick(Window *window, int x, int y);
static void OnKey(Window *window, int key);

Window g_LauncherWindow = {
    .Title = "Start",
    .Frame = {0, 0, WIDTH, HEIGHT},
    .Popup = POPUP_CENTER,
    .Draw = Draw,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnKey = OnKey,
};

// ---- Search ----

// The capital letters don't matter
static bool Contains(const char *text, const char *part)
{
  for (; *text; text++)
  {
    int i = 0;
    while (part[i] != '\0' && tolower(text[i]) == tolower(part[i]))
    {
      i++;
    }
    if (part[i] == '\0')
    {
      return true;
    }
  }
  return false;
}

static void FindFiles(void)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;
  char name[FAT_NAME_SIZE], path[FS_MAX_PATH];

  g_FileCount = 0;
  for (int i = -1; i < g_FileCount; i++) // the list gets longer in the meantime
  {
    const char *parent = (i < 0) ? "/" : g_Files[i].Path;
    if ((i >= 0 && !g_Files[i].IsDirectory) || !FS_Open(parent, &directory))
    {
      continue;
    }
    while (g_FileCount < MAX_FILES && FAT_ReadEntry(&directory, &entry))
    {
      FAT_GetEntryName(&entry, name);
      if (name[0] != '.' && FS_ResolvePath(parent, name, path) && strlen(path) < MAX_FILE_PATH)
      {
        strcpy(g_Files[g_FileCount].Path, path);
        g_Files[g_FileCount++].IsDirectory = (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) != 0;
      }
    }
  }
}

static void AddResult(ResultKind kind, int index)
{
  // the last place is for the command
  if (g_ResultCount < MAX_RESULTS - (kind != RESULT_COMMAND))
  {
    g_Results[g_ResultCount++] = (Result){kind, index};
  }
}

static bool Calculate(void)
{
  long long number;
  bool hasOperator = false;
  for (const char *c = g_Query; *c; c++)
  {
    hasOperator = hasOperator || strchr("+-*/%", *c) != NULL;
  }
  if (!hasOperator || CALCULATOR_Evaluate(g_Query, &number) != NULL)
  {
    return false;
  }
  snprintf(g_Number, sizeof(g_Number), "= %lld", number);
  return true;
}

static void Search(void)
{
  g_ResultCount = 0;
  g_Selected = 0;
  WINDOW_Invalidate(&g_LauncherWindow);
  if (g_Query[0] == '\0')
  {
    return;
  }

  if (Calculate())
  {
    AddResult(RESULT_NUMBER, 0);
  }
  for (size_t i = 0; i < SIZE(g_Apps); i++)
  {
    if (Contains(g_Apps[i].Label, g_Query))
    {
      AddResult(RESULT_APP, i);
    }
  }
  for (size_t i = 0; i < SIZE(g_Actions); i++)
  {
    if (Contains(g_Actions[i].Label, g_Query))
    {
      AddResult(RESULT_ACTION, i);
    }
  }
  for (int i = 0; i < g_FileCount; i++)
  {
    if (Contains(strrchr(g_Files[i].Path, '/') + 1, g_Query))
    {
      AddResult(RESULT_FILE, i);
    }
  }
  AddResult(RESULT_COMMAND, 0);
}

static void OnOpen(Window *window)
{
  (void)window;
  g_Query[0] = '\0';
  FindFiles();
  Search();
}

// ---- Opening ----

static void OpenApp(int index)
{
  if (g_Apps[index].Window != NULL)
  {
    WINDOW_Open(g_Apps[index].Window); // which closes this one
  }
  else if (g_Apps[index].Program != NULL)
  {
    WINDOW_Close(&g_LauncherWindow);
    PROGRAM_Launch(g_Apps[index].Program, NULL);
  }
  else
  {
    TERMINAL_RunCommand(g_Apps[index].Command);
  }
}

static void OpenResult(Result result)
{
  switch (result.Kind)
  {
  case RESULT_APP:
    OpenApp(result.Index);
    break;
  case RESULT_ACTION:
    WINDOW_Close(&g_LauncherWindow); // so it isn't in the screenshot
    g_Actions[result.Index].Execute();
    break;
  case RESULT_FILE:
    WINDOW_Close(&g_LauncherWindow);
    FILES_OpenPath(g_Files[result.Index].Path);
    break;
  case RESULT_NUMBER:
    // continue with the result
    snprintf(g_Query, sizeof(g_Query), "%s", g_Number + 2);
    Search();
    break;
  case RESULT_COMMAND:
    TERMINAL_RunCommand(g_Query);
    break;
  }
}

// ---- Drawing ----

static Rect GetApp(int index)
{
  return (Rect){PADDING + index % COLUMNS * ITEM_WIDTH, LIST_Y + index / COLUMNS * ITEM_HEIGHT, ITEM_WIDTH, ITEM_HEIGHT};
}

static Rect GetResult(int index)
{
  return (Rect){PADDING, LIST_Y + index * ROW_HEIGHT, WIDTH - 2 * PADDING, ROW_HEIGHT};
}

static Rect GetPowerButton(void)
{
  return (Rect){WIDTH - PADDING - 40, HEIGHT - FOOTER_HEIGHT + 8, 40, 40};
}

static Rect Place(Rect content, Rect rect)
{
  return (Rect){content.X + rect.X, content.Y + rect.Y, rect.Width, rect.Height};
}

static void DrawSearch(Rect content)
{
  Rect field = Place(content, (Rect){PADDING, SEARCH_Y, WIDTH - 2 * PADDING, SEARCH_HEIGHT});
  int x = field.X + 44;
  int y = field.Y + (SEARCH_HEIGHT - FONT_GetLineHeight(FONT_NORMAL)) / 2;

  GFX_FillRounded(field, CONTROL_RADIUS, UI_FIELD);
  GFX_DrawOutline(field, CORNERS_All(CONTROL_RADIUS), UI_LINE);
  GFX_FillRounded((Rect){field.X + 2, field.Y + SEARCH_HEIGHT - 2, field.Width - 4, 2}, 1, UI_ACCENT);
  SYMBOL_Draw(SYMBOL_SEARCH, field.X + 16, field.Y + 12, UI_MUTED);
  if (g_Query[0] == '\0')
  {
    GFX_DrawText(x + 4, y, FONT_NORMAL, UI_MUTED, "Search apps and files, calculate, or run a command");
  }
  x = GFX_DrawText(x, y, FONT_NORMAL, UI_STRONG, g_Query);
  GFX_FillRect((Rect){x + 1, y, 1, FONT_GetLineHeight(FONT_NORMAL)}, UI_STRONG);
}

static void DrawApps(Rect content)
{
  for (size_t i = 0; i < SIZE(g_Apps); i++)
  {
    Rect item = Place(content, GetApp(i));
    if ((int)i == g_Selected)
    {
      GFX_FillRounded(RECT_Grow(item, -4), CONTROL_RADIUS, UI_CARD_ACTIVE);
    }
    ICON_Draw(g_Apps[i].Icon, item.X + (ITEM_WIDTH - ICON_SIZE) / 2, item.Y + 16);
    GFX_DrawTextCentered((Rect){item.X, item.Y + 74, ITEM_WIDTH, 18}, FONT_SMALL, UI_TEXT, g_Apps[i].Label);
  }
}

static void DrawResults(Rect content)
{
  for (int i = 0; i < g_ResultCount; i++)
  {
    Result result = g_Results[i];
    Rect row = Place(content, GetResult(i));
    int y = row.Y + (ROW_HEIGHT - FONT_GetLineHeight(FONT_NORMAL)) / 2;
    SymbolId symbol = SYMBOL_PROGRAM;
    const char *label = g_Query, *detail = "Run in the terminal";

    switch (result.Kind)
    {
    case RESULT_APP:
      label = g_Apps[result.Index].Label;
      detail = "App";
      break;
    case RESULT_ACTION:
      label = g_Actions[result.Index].Label;
      symbol = g_Actions[result.Index].Symbol;
      detail = "Action";
      break;
    case RESULT_FILE:
      label = strrchr(g_Files[result.Index].Path, '/') + 1;
      symbol = g_Files[result.Index].IsDirectory ? SYMBOL_FOLDER : SYMBOL_DOCUMENT;
      detail = g_Files[result.Index].Path;
      break;
    case RESULT_NUMBER:
      label = g_Number;
      symbol = SYMBOL_CALCULATOR;
      detail = "Calculator";
      break;
    case RESULT_COMMAND:
      break;
    }

    if (i == g_Selected)
    {
      GFX_FillRounded((Rect){row.X, row.Y + 1, row.Width, row.Height - 2}, CONTROL_RADIUS, UI_CARD_ACTIVE);
      GFX_FillRounded((Rect){row.X, row.Y + 12, 3, row.Height - 24}, 1, UI_ACCENT);
    }
    if (result.Kind == RESULT_APP)
    {
      ICON_DrawScaled(g_Apps[result.Index].Icon, row.X + 12, row.Y + 8, 24);
    }
    else
    {
      SYMBOL_Draw(symbol, row.X + 16, row.Y + 12, UI_TEXT);
    }
    GFX_DrawTextLimited(row.X + 50, y, 240, FONT_NORMAL, UI_STRONG, label);
    GFX_DrawTextLimited(row.X + 304, y + 1, row.Width - 316, FONT_SMALL, UI_MUTED, detail);
  }
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  bool isSearching = g_Query[0] != '\0';

  DrawSearch(content);
  GFX_DrawText(content.X + PADDING + 6, content.Y + 76, FONT_BOLD, UI_STRONG, isSearching ? "Results" : "All apps");
  if (isSearching)
  {
    DrawResults(content);
  }
  else
  {
    DrawApps(content);
  }

  Rect footer = {content.X, content.Y + HEIGHT - FOOTER_HEIGHT, WIDTH, FOOTER_HEIGHT};
  Rect power = Place(content, GetPowerButton());
  GFX_FillGradient(footer, (Corners){0, 0, WINDOW_RADIUS, WINDOW_RADIUS}, UI_CARD, UI_CARD);
  GFX_FillRect((Rect){footer.X, footer.Y, WIDTH, 1}, UI_LINE);
  SYMBOL_DrawScaled(SYMBOL_LOGO, footer.X + PADDING + 6, footer.Y + 18, 20, UI_STRONG);
  GFX_DrawText(footer.X + PADDING + 38, footer.Y + 19, FONT_BOLD, UI_STRONG, OS_NAME " " OS_VERSION);
  SYMBOL_Draw(SYMBOL_POWER, power.X + 12, power.Y + 12, UI_STRONG);
}

// ---- Input ----

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  if (RECT_Contains(GetPowerButton(), x, y))
  {
    OpenPower();
    return;
  }
  if (g_Query[0] == '\0')
  {
    for (size_t i = 0; i < SIZE(g_Apps); i++)
    {
      if (RECT_Contains(GetApp(i), x, y))
      {
        OpenApp(i);
        return;
      }
    }
  }
  for (int i = 0; i < g_ResultCount; i++)
  {
    if (RECT_Contains(GetResult(i), x, y))
    {
      OpenResult(g_Results[i]);
      return;
    }
  }
}

static void MoveSelection(int amount, int count)
{
  g_Selected = max(min(g_Selected + amount, count - 1), 0);
  WINDOW_Invalidate(&g_LauncherWindow);
}

static void OnKey(Window *window, int key)
{
  (void)window;
  bool isSearching = g_Query[0] != '\0';
  int count = isSearching ? g_ResultCount : (int)SIZE(g_Apps);
  size_t length = strlen(g_Query);

  switch (key)
  {
  case KEY_ESCAPE:
    WINDOW_Close(&g_LauncherWindow);
    break;
  case KEY_UP:
    MoveSelection(isSearching ? -1 : -COLUMNS, count);
    break;
  case KEY_DOWN:
    MoveSelection(isSearching ? 1 : COLUMNS, count);
    break;
  case KEY_LEFT:
  case KEY_RIGHT:
    if (!isSearching)
    {
      MoveSelection((key == KEY_LEFT) ? -1 : 1, count);
    }
    break;
  case '\n':
    if (isSearching)
    {
      OpenResult(g_Results[g_Selected]);
    }
    else
    {
      OpenApp(g_Selected);
    }
    break;
  case '\b':
    if (length > 0)
    {
      g_Query[length - 1] = '\0';
      Search();
    }
    break;
  default:
    if (key >= ' ' && key < 127 && length < MAX_QUERY)
    {
      g_Query[length] = key;
      g_Query[length + 1] = '\0';
      Search();
    }
    break;
  }
}
