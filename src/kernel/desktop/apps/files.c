#include "../desktop.h"
#include "../controls.h"
#include "../image.h"
#include "apps.h"
#include <core/memory.h>
#include <core/arrays.h>
#include <core/minmax.h>
#include <core/string.h>
#include <fs/filesystem.h>
#include <shell/shell.h>
#include <stddef.h>
#include <stdio.h>

// Shows the files; clicking on them opens them

#define WIDTH 820
#define HEIGHT 500
#define SIDEBAR_WIDTH 196
#define HEADER_HEIGHT 62
#define ITEM_WIDTH 108
#define ITEM_HEIGHT 100
#define MAX_ITEMS 256

static const struct
{
  const char *Label, *Path;
  SymbolId Symbol;
} g_Places[] = {
    {"Home", "/", SYMBOL_HOME},
    {"Documents", "/docs", SYMBOL_DOCUMENT},
    {"Pictures", "/pictures", SYMBOL_PICTURE},
    {"Screenshots", "/shots", SYMBOL_CAMERA},
    {"BASIC", "/basic", SYMBOL_CODE},
    {"Programs", "/bin", SYMBOL_PROGRAM},
};

typedef struct
{
  char Name[FAT_NAME_SIZE];
  bool IsDirectory;
  uint32_t Size;
} Item;

static char g_Path[FS_MAX_PATH] = "/";
static Item g_Items[MAX_ITEMS];
static int g_ItemCount = 0;
static int g_FirstRow = 0;
static uint32_t g_ChangeCount; // of the file system, when it was read

static void Draw(Window *window, Rect content);
static void OnClick(Window *window, int x, int y);
static void OnWheel(Window *window, int amount);
static void OnTick(Window *window);
static void DrawSidebar(Window *window, Rect sidebar);
static void OnSidebarClick(Window *window, int x, int y);
static void OnResize(Window *window);
static void OnOpen(Window *window);

Window g_FilesWindow = {
    .Title = "Files",
    .Frame = {0, 0, WIDTH, HEIGHT},
    .SidebarWidth = SIDEBAR_WIDTH,
    .CanResize = true,
    .DrawSidebar = DrawSidebar,
    .OnSidebarClick = OnSidebarClick,
    .OnResize = OnResize,
    .Draw = Draw,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnWheel = OnWheel,
    .OnTick = OnTick,
};

// ---- Position of the files ----

static int GetColumns(void)
{
  return max(WINDOW_GetContent(&g_FilesWindow).Width / ITEM_WIDTH, 1);
}

static int GetVisibleRows(void)
{
  return max((WINDOW_GetContent(&g_FilesWindow).Height - HEADER_HEIGHT) / ITEM_HEIGHT, 1);
}

static int GetRowCount(void)
{
  return (g_ItemCount + GetColumns() - 1) / GetColumns();
}

static int GetGridX(void)
{
  return (WINDOW_GetContent(&g_FilesWindow).Width - GetColumns() * ITEM_WIDTH) / 2;
}

static void LimitScroll(void)
{
  g_FirstRow = max(min(g_FirstRow, GetRowCount() - GetVisibleRows()), 0);
}

// Directories first, then by name
static void SortItems(void)
{
  for (int i = 1; i < g_ItemCount; i++)
  {
    Item item = g_Items[i];
    int j = i;
    for (; j > 0; j--)
    {
      const Item *previous = &g_Items[j - 1];
      if (previous->IsDirectory != item.IsDirectory ? previous->IsDirectory : strcmp(previous->Name, item.Name) <= 0)
      {
        break;
      }
      g_Items[j] = *previous;
    }
    g_Items[j] = item;
  }
}

static void Load(void)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;

  g_ItemCount = 0;
  g_ChangeCount = FS_GetChangeCount();

  if (!FS_Open(g_Path, &directory) || !directory.IsDirectory)
  {
    strcpy(g_Path, "/"); // it was deleted
    if (!FS_Open(g_Path, &directory))
    {
      return;
    }
  }

  while (g_ItemCount < MAX_ITEMS && FAT_ReadEntry(&directory, &entry))
  {
    Item *item = &g_Items[g_ItemCount];
    FAT_GetEntryName(&entry, item->Name);
    item->IsDirectory = (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) != 0;
    item->Size = entry.Size;
    g_ItemCount += (item->Name[0] != '.');
  }
  SortItems();

  LimitScroll();
}

static void OnResize(Window *window)
{
  (void)window;
  LimitScroll();
}

static void OnOpen(Window *window)
{
  (void)window;
  Load();
}

static void OnTick(Window *window)
{
  (void)window;
  if (g_ChangeCount != FS_GetChangeCount())
  {
    Load();
    WINDOW_Invalidate(&g_FilesWindow);
  }
}

static bool IsInPrograms(void)
{
  return strcmp(g_Path, PROGRAMS_DIRECTORY) == 0;
}

static Rect GetBackButton(void)
{
  return (Rect){18, 14, 34, 34};
}

static void DrawItem(const Item *item, int x, int y)
{
  char text[32] = "";
  IconId icon = item->IsDirectory               ? ICON_FOLDER
                : IsInPrograms()                ? ICON_PROGRAM
                : IMAGE_IsSupported(item->Name) ? ICON_PICTURE
                                                : ICON_DOCUMENT;

  ICON_Draw(icon, x + (ITEM_WIDTH - ICON_SIZE) / 2, y + 4);
  GFX_DrawTextCentered((Rect){x, y + 56, ITEM_WIDTH, 18}, FONT_NORMAL, UI_TEXT, item->Name);
  if (!item->IsDirectory)
  {
    if (item->Size < 1024)
    {
      snprintf(text, sizeof(text), "%lu bytes", item->Size);
    }
    else
    {
      snprintf(text, sizeof(text), "%lu KB", (item->Size + 1023) / 1024);
    }
    GFX_DrawTextCentered((Rect){x, y + 74, ITEM_WIDTH, 16}, FONT_SMALL, UI_MUTED, text);
  }
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  char text[32];
  int columns = GetColumns();
  int visibleRows = GetVisibleRows();
  bool canGoBack = strcmp(g_Path, "/") != 0;

  CONTROL_DrawSymbolButton(CONTROL_Place(content, GetBackButton()), SYMBOL_LEFT, canGoBack);
  GFX_DrawTextLimited(content.X + 64, content.Y + 19, content.Width - 180, FONT_TITLE, UI_STRONG,
                      canGoBack ? strrchr(g_Path, '/') + 1 : "Home");

  snprintf(text, sizeof(text), "%d item%s", g_ItemCount, (g_ItemCount == 1) ? "" : "s");
  int width = FONT_GetTextWidth(FONT_SMALL, text) + 20;
  Rect badge = {content.X + content.Width - 20 - width, content.Y + 20, width, 22};
  GFX_FillRounded(badge, 6, UI_CARD);
  GFX_DrawTextCentered(badge, FONT_SMALL, UI_TEXT, text);

  for (int i = g_FirstRow * columns; i < min(g_ItemCount, (g_FirstRow + visibleRows) * columns); i++)
  {
    DrawItem(&g_Items[i], content.X + GetGridX() + i % columns * ITEM_WIDTH,
             content.Y + HEADER_HEIGHT + (i / columns - g_FirstRow) * ITEM_HEIGHT);
  }

  // position of the visible part
  int rows = GetRowCount();
  if (rows > visibleRows)
  {
    int height = visibleRows * ITEM_HEIGHT - 8;
    GFX_FillRounded((Rect){content.X + content.Width - 10, content.Y + HEADER_HEIGHT + height * g_FirstRow / rows,
                           4, height * visibleRows / rows},
                    2, UI_CARD_ACTIVE);
  }
}

static void DrawSidebar(Window *window, Rect sidebar)
{
  (void)window;
  for (size_t i = 0; i < SIZE(g_Places); i++)
  {
    CONTROL_DrawSidebarItem(sidebar, i, g_Places[i].Symbol, g_Places[i].Label,
                            strcmp(g_Path, g_Places[i].Path) == 0);
  }
}

static void GoTo(const char *path)
{
  char newPath[FS_MAX_PATH];
  if (FS_ResolvePath(g_Path, path, newPath))
  {
    strcpy(g_Path, newPath);
    g_FirstRow = 0;
    Load();
    WINDOW_Invalidate(&g_FilesWindow);
  }
}

static bool HasExtension(const char *name, const char *extension)
{
  size_t length = strlen(name);
  size_t extensionLength = strlen(extension);
  return length > extensionLength && strcmp(&name[length - extensionLength], extension) == 0;
}

static bool IsProgram(const char *path)
{
  char directory[FS_MAX_PATH];
  return FS_ResolvePath(path, "..", directory) && strcmp(directory, PROGRAMS_DIRECTORY) == 0;
}

void FILES_OpenPath(const char *path)
{
  char command[SHELL_MAX_LINE];
  bool isBasic = HasExtension(path, ".bas");
  if ((isBasic || IsProgram(path)) && strlen(path) + sizeof("basic ") < sizeof(command))
  {
    snprintf(command, sizeof(command), "%s%s", isBasic ? "basic " : "", path);
    TERMINAL_RunCommand(command);
    return;
  }
  DESKTOP_OpenPath(path);
}

static void OpenItem(const Item *item)
{
  char path[FS_MAX_PATH];
  if (item->IsDirectory)
  {
    GoTo(item->Name);
  }
  else if (FS_ResolvePath(g_Path, item->Name, path))
  {
    FILES_OpenPath(path);
  }
}

static void OnSidebarClick(Window *window, int x, int y)
{
  (void)window;
  int index = CONTROL_FindSidebarItem(SIDEBAR_WIDTH, x, y);
  if (index >= 0 && index < (int)SIZE(g_Places))
  {
    GoTo(g_Places[index].Path);
  }
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  if (RECT_Contains(GetBackButton(), x, y))
  {
    GoTo("..");
    return;
  }

  int column = (x - GetGridX()) / ITEM_WIDTH;
  int row = (y - HEADER_HEIGHT) / ITEM_HEIGHT;
  if (x < GetGridX() || column >= GetColumns() || y < HEADER_HEIGHT || row >= GetVisibleRows())
  {
    return;
  }
  int index = (g_FirstRow + row) * GetColumns() + column;
  if (index < g_ItemCount)
  {
    OpenItem(&g_Items[index]);
  }
}

static void OnWheel(Window *window, int amount)
{
  (void)window;
  g_FirstRow += amount;
  LimitScroll();
  WINDOW_Invalidate(&g_FilesWindow);
}

void FILES_OpenDirectoryWindow(const char *path)
{
  WINDOW_Open(&g_FilesWindow);
  GoTo(path);
}
