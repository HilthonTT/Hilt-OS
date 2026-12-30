#include "../desktop.h"
#include "../controls.h"
#include "../dialog.h"
#include "../image.h"
#include "../menu.h"
#include "apps.h"
#include <core/arrays.h>
#include <core/ctype.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <fs/tree.h>
#include <shell/shell.h>
#include <stddef.h>
#include <stdio.h>

// The file manager. A click selects, a double click opens, and the right button has a menu.

#define WIDTH 820
#define HEIGHT 500
#define SIDEBAR_WIDTH 196
#define HEADER_HEIGHT 62
#define ITEM_WIDTH 108
#define ITEM_HEIGHT 100
#define MAX_ITEMS 256
#define DOUBLE_CLICK_TIME 500 // milliseconds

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

static int g_Selected = -1;
static int g_LastClicked = -1; // to notice a double click
static uint64_t g_LastClickTime = 0;

// For cut, copy and paste; empty if there isn't anything
static char g_Clipboard[FS_MAX_PATH] = "";
static bool g_IsCut = false;

// The new name of the selected item, while it is written
static bool g_IsRenaming = false;
static char g_NewName[FAT_NAME_SIZE];
static int g_Cursor;
static bool g_IsNameMarked; // everything before the cursor: writing replaces it

static void Draw(Window *window, Rect content);
static void OnClick(Window *window, int x, int y);
static void OnRightClick(Window *window, int x, int y);
static void OnKey(Window *window, int key);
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
    .OnRightClick = OnRightClick,
    .OnKey = OnKey,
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

// Position of an item in the window
static Rect GetItemRect(int index)
{
  int columns = GetColumns();
  return (Rect){GetGridX() + index % columns * ITEM_WIDTH, HEADER_HEIGHT + (index / columns - g_FirstRow) * ITEM_HEIGHT,
                ITEM_WIDTH, ITEM_HEIGHT};
}

static int FindItemAt(int x, int y) // -1 if there isn't any
{
  for (int i = g_FirstRow * GetColumns(); i < min(g_ItemCount, (g_FirstRow + GetVisibleRows()) * GetColumns()); i++)
  {
    if (RECT_Contains(GetItemRect(i), x, y))
    {
      return i;
    }
  }
  return -1;
}

static void Select(int index)
{
  g_Selected = index;
  if (index >= 0)
  {
    // make it visible
    int row = index / GetColumns();
    g_FirstRow = max(min(g_FirstRow, row), row - GetVisibleRows() + 1);
    LimitScroll();
  }
  WINDOW_Invalidate(&g_FilesWindow);
}

static void SelectName(const char *name)
{
  int index = g_ItemCount - 1;
  while (index >= 0 && strcmp(g_Items[index].Name, name) != 0)
  {
    index--;
  }
  Select(index);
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
  char selected[FAT_NAME_SIZE] = "";

  if (g_Selected >= 0)
  {
    strcpy(selected, g_Items[g_Selected].Name);
  }
  g_ItemCount = 0;
  g_LastClicked = -1;
  g_ChangeCount = FS_GetChangeCount();

  if (!FS_Open(g_Path, &directory) || !directory.IsDirectory)
  {
    strcpy(g_Path, "/"); // it was deleted
    if (!FS_Open(g_Path, &directory))
    {
      g_Selected = -1;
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

  // the same one stays selected, without moving the view
  g_Selected = g_ItemCount - 1;
  while (g_Selected >= 0 && strcmp(g_Items[g_Selected].Name, selected) != 0)
  {
    g_Selected--;
  }
  g_IsRenaming = g_IsRenaming && g_Selected >= 0;
}

static void OnResize(Window *window)
{
  (void)window;
  LimitScroll();
}

static void OnOpen(Window *window)
{
  (void)window;
  g_IsRenaming = false;
  g_Selected = -1;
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

static Rect GetNewButton(int width)
{
  return (Rect){width - 18 - 34, 14, 34, 34};
}

static bool IsInClipboard(const Item *item)
{
  char path[FS_MAX_PATH];
  return g_Clipboard[0] != '\0' && FS_ResolvePath(g_Path, item->Name, path) && strcmp(path, g_Clipboard) == 0;
}

// The new name, while it is written
static void DrawNameField(int x, int y)
{
  char beforeCursor[FAT_NAME_SIZE];
  int textWidth = FONT_GetTextWidth(FONT_NORMAL, g_NewName);
  int width = max(ITEM_WIDTH - 6, textWidth + 14);
  Rect field = {x + (ITEM_WIDTH - width) / 2, y + 54, width, 23};
  int textX = field.X + (width - textWidth) / 2;

  strcpy(beforeCursor, g_NewName);
  beforeCursor[g_Cursor] = '\0';
  int cursorX = textX + FONT_GetTextWidth(FONT_NORMAL, beforeCursor);

  GFX_FillRounded(field, 4, UI_PLATE);
  GFX_FillRounded(field, 4, UI_FIELD);
  GFX_DrawOutline(field, CORNERS_All(4), UI_ACCENT);
  if (g_IsNameMarked)
  {
    GFX_FillRect((Rect){textX - 1, field.Y + 3, cursorX - textX + 2, field.Height - 6}, UI_CARD_ACTIVE);
  }
  GFX_DrawText(textX, y + 56, FONT_NORMAL, UI_STRONG, g_NewName);
  GFX_FillRect((Rect){cursorX, field.Y + 4, 1, field.Height - 8}, UI_STRONG);
}

static void DrawItem(int index, Rect content)
{
  const Item *item = &g_Items[index];
  Rect rect = CONTROL_Place(content, GetItemRect(index));
  int x = rect.X, y = rect.Y;
  char text[32] = "";
  IconId icon = item->IsDirectory               ? ICON_FOLDER
                : IsInPrograms()                ? ICON_PROGRAM
                : IMAGE_IsSupported(item->Name) ? ICON_PICTURE
                                                : ICON_DOCUMENT;

  if (index == g_Selected)
  {
    GFX_FillRounded((Rect){x + 2, y, ITEM_WIDTH - 4, ITEM_HEIGHT - 6}, CONTROL_RADIUS, UI_CARD_ACTIVE);
  }
  ICON_Draw(icon, x + (ITEM_WIDTH - ICON_SIZE) / 2, y + 4);
  if (index == g_Selected && g_IsRenaming)
  {
    DrawNameField(x, y);
    return;
  }

  uint32_t color = (g_IsCut && IsInClipboard(item)) ? UI_MUTED : UI_TEXT; // it is leaving
  GFX_DrawTextCentered((Rect){x, y + 56, ITEM_WIDTH, 18}, FONT_NORMAL, color, item->Name);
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
  GFX_DrawTextLimited(content.X + 64, content.Y + 19, content.Width - 230, FONT_TITLE, UI_STRONG,
                      canGoBack ? strrchr(g_Path, '/') + 1 : "Home");

  snprintf(text, sizeof(text), "%d item%s", g_ItemCount, (g_ItemCount == 1) ? "" : "s");
  int width = FONT_GetTextWidth(FONT_SMALL, text) + 20;
  CONTROL_DrawSymbolButton(CONTROL_Place(content, GetNewButton(content.Width)), SYMBOL_PLUS, true);
  Rect badge = {content.X + content.Width - 64 - width, content.Y + 20, width, 22};
  GFX_FillRounded(badge, 6, UI_CARD);
  GFX_DrawTextCentered(badge, FONT_SMALL, UI_TEXT, text);

  for (int i = g_FirstRow * columns; i < min(g_ItemCount, (g_FirstRow + visibleRows) * columns); i++)
  {
    DrawItem(i, content);
  }
  if (g_ItemCount == 0)
  {
    GFX_DrawTextCentered((Rect){content.X, content.Y + HEADER_HEIGHT + 40, content.Width, 24}, FONT_NORMAL, UI_MUTED,
                         "This folder is empty");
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
    g_Selected = -1;
    g_IsRenaming = false;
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

static void GoToParent(void)
{
  char name[FAT_NAME_SIZE] = "";
  if (strcmp(g_Path, "/") != 0)
  {
    snprintf(name, sizeof(name), "%s", strrchr(g_Path, '/') + 1);
    GoTo("..");
    SelectName(name); // where it comes from
  }
}

// ---- Changing the files ----

// The path of the selected item; false if there isn't any
static bool GetSelectedPath(char pathOut[FS_MAX_PATH])
{
  return g_Selected >= 0 && FS_ResolvePath(g_Path, g_Items[g_Selected].Name, pathOut);
}

// Shows a message if something didn't work
static bool Check(const char *title, FAT_Status status)
{
  if (status != FAT_OK)
  {
    DESKTOP_Notify(title, (status == FAT_ERROR_INVALID_NAME) ? "Use up to 8 letters, plus 3 after a dot"
                                                             : FS_GetErrorMessage(status));
  }
  return status == FAT_OK;
}

static void OpenSelected(void)
{
  char path[FS_MAX_PATH];
  if (!GetSelectedPath(path))
  {
    return;
  }
  if (g_Items[g_Selected].IsDirectory)
  {
    GoTo(path);
  }
  else
  {
    FILES_OpenPath(path);
  }
}

static void StartRename(void)
{
  if (g_Selected < 0)
  {
    return;
  }
  strcpy(g_NewName, g_Items[g_Selected].Name);
  const char *dot = strrchr(g_NewName, '.');
  g_Cursor = (dot != NULL) ? dot - g_NewName : (int)strlen(g_NewName);
  g_IsNameMarked = true; // but not the extension
  g_IsRenaming = true;
  Select(g_Selected);
}

// If it isn't possible, the user can correct the name
static bool AcceptRename(void)
{
  char path[FS_MAX_PATH], newPath[FS_MAX_PATH];
  if (!g_IsRenaming)
  {
    return true;
  }

  FAT_Status status = FAT_ERROR_INVALID_NAME;
  if (g_NewName[0] != '\0' && GetSelectedPath(path) && FS_ResolvePath(g_Path, g_NewName, newPath))
  {
    status = (strcmp(path, newPath) == 0) ? FAT_OK : FS_Rename(path, newPath);
  }
  if (!Check("It can't have this name", status))
  {
    return false;
  }
  g_IsRenaming = false;
  Load();
  SelectName(g_NewName);
  return true;
}

// When something else is used
static void FinishRename(void)
{
  if (!AcceptRename())
  {
    g_IsRenaming = false;
    WINDOW_Invalidate(&g_FilesWindow);
  }
}

static void Create(bool isDirectory)
{
  char path[FS_MAX_PATH];
  FAT_Status status = FAT_ERROR_INVALID_NAME;
  if (TREE_FindFreePath(g_Path, isDirectory ? "folder" : "new.txt", path))
  {
    status = isDirectory ? FS_CreateDirectory(path) : FS_WriteFile(path, "", 0);
  }
  if (Check(isDirectory ? "The folder can't be created" : "The file can't be created", status))
  {
    Load();
    SelectName(strrchr(path, '/') + 1);
    StartRename();
  }
}

static void PutInClipboard(bool isCut)
{
  char path[FS_MAX_PATH];
  if (GetSelectedPath(path))
  {
    strcpy(g_Clipboard, path);
    g_IsCut = isCut;
    WINDOW_Invalidate(&g_FilesWindow);
  }
}

static void Paste(void)
{
  char path[FS_MAX_PATH];
  if (g_Clipboard[0] == '\0')
  {
    return;
  }

  const char *name = strrchr(g_Clipboard, '/') + 1;
  FAT_Status status = FAT_ERROR_INVALID_NAME;
  if (g_IsCut)
  {
    // nothing is replaced: if there is something with this name, it fails
    status = FS_ResolvePath(g_Path, name, path) ? FS_Rename(g_Clipboard, path) : FAT_ERROR_INVALID_NAME;
  }
  else if (TREE_FindFreePath(g_Path, name, path))
  {
    status = TREE_Copy(g_Clipboard, path);
  }

  if (Check(g_IsCut ? "It can't be moved" : "It can't be copied", status))
  {
    if (g_IsCut)
    {
      g_Clipboard[0] = '\0'; // it isn't there anymore
    }
    Load();
    SelectName(strrchr(path, '/') + 1);
  }
}

static char g_PathToDelete[FS_MAX_PATH]; // the selection could change in the meantime

static void Delete(void)
{
  Check("It can't be deleted", TREE_Remove(g_PathToDelete));
  Load(); // even if it fails, some things can be gone
  WINDOW_Invalidate(&g_FilesWindow);
}

static void AskToDelete(void)
{
  char title[48];
  if (GetSelectedPath(g_PathToDelete))
  {
    const Item *item = &g_Items[g_Selected];
    snprintf(title, sizeof(title), "Delete %s?", item->Name);
    DIALOG_Confirm(title, item->IsDirectory ? "Everything in this folder will be deleted too." : "It can't be recovered.",
                   "Delete", Delete);
  }
}

// ---- Menus ----

typedef enum
{
  ACTION_OPEN,
  ACTION_WALLPAPER,
  ACTION_CUT,
  ACTION_COPY,
  ACTION_PASTE,
  ACTION_RENAME,
  ACTION_DELETE,
  ACTION_NEW_FOLDER,
  ACTION_NEW_FILE,
} Action;

static void Execute(int action)
{
  char path[FS_MAX_PATH];
  switch ((Action)action)
  {
  case ACTION_OPEN:
    OpenSelected();
    break;
  case ACTION_WALLPAPER:
    if (GetSelectedPath(path))
    {
      DESKTOP_SetWallpaper(path);
    }
    break;
  case ACTION_CUT:
  case ACTION_COPY:
    PutInClipboard(action == ACTION_CUT);
    break;
  case ACTION_PASTE:
    Paste();
    break;
  case ACTION_RENAME:
    StartRename();
    break;
  case ACTION_DELETE:
    AskToDelete();
    break;
  case ACTION_NEW_FOLDER:
  case ACTION_NEW_FILE:
    Create(action == ACTION_NEW_FOLDER);
    break;
  }
}

// For the selected item or, if there isn't any, for the directory
static void OpenMenu(int x, int y)
{
  MenuItem items[MENU_MAX_ITEMS];
  int count = 0;
  Rect content = WINDOW_GetContent(&g_FilesWindow);

  if (g_Selected >= 0)
  {
    const Item *item = &g_Items[g_Selected];
    items[count++] = (MenuItem){ACTION_OPEN, "Open", "Enter", false, false};
    if (!item->IsDirectory && IMAGE_IsSupported(item->Name))
    {
      items[count++] = (MenuItem){ACTION_WALLPAPER, "Use as wallpaper", NULL, false, false};
    }
    items[count++] = (MenuItem){ACTION_CUT, "Cut", "Ctrl+X", true, false};
    items[count++] = (MenuItem){ACTION_COPY, "Copy", "Ctrl+C", false, false};
    items[count++] = (MenuItem){ACTION_RENAME, "Rename", "F2", true, false};
    items[count++] = (MenuItem){ACTION_DELETE, "Delete", "Delete", false, false};
  }
  else
  {
    items[count++] = (MenuItem){ACTION_NEW_FOLDER, "New folder", "Ctrl+N", false, false};
    items[count++] = (MenuItem){ACTION_NEW_FILE, "New text file", NULL, false, false};
    items[count++] = (MenuItem){ACTION_PASTE, "Paste", "Ctrl+V", true, g_Clipboard[0] == '\0'};
  }
  MENU_Open(content.X + x, content.Y + y, items, count, Execute);
}

// ---- Input ----

static void OnSidebarClick(Window *window, int x, int y)
{
  (void)window;
  FinishRename();
  int index = CONTROL_FindSidebarItem(SIDEBAR_WIDTH, x, y);
  if (index >= 0 && index < (int)SIZE(g_Places))
  {
    GoTo(g_Places[index].Path);
  }
}

static void OnClick(Window *window, int x, int y)
{
  FinishRename();
  Rect button = GetNewButton(WINDOW_GetContent(window).Width);
  if (RECT_Contains(GetBackButton(), x, y))
  {
    GoToParent();
    return;
  }
  if (RECT_Contains(button, x, y))
  {
    Select(-1);
    OpenMenu(button.X, button.Y + button.Height + 4);
    return;
  }

  int index = FindItemAt(x, y);
  uint64_t now = PIT_GetMilliseconds();
  bool isDouble = index >= 0 && index == g_LastClicked && now - g_LastClickTime < DOUBLE_CLICK_TIME;
  Select(index);
  g_LastClicked = isDouble ? -1 : index;
  g_LastClickTime = now;
  if (isDouble)
  {
    OpenSelected();
  }
}

static void OnRightClick(Window *window, int x, int y)
{
  (void)window;
  FinishRename();
  Select(FindItemAt(x, y));
  OpenMenu(x, y);
}

static void EraseInName(void)
{
  int removed = g_IsNameMarked ? g_Cursor : min(g_Cursor, 1);
  memmove(&g_NewName[g_Cursor - removed], &g_NewName[g_Cursor], strlen(g_NewName) - g_Cursor + 1);
  g_Cursor -= removed;
  g_IsNameMarked = false;
}

static void InsertInName(int key)
{
  if (g_IsNameMarked)
  {
    EraseInName();
  }
  int length = strlen(g_NewName);
  if (length + 1 < FAT_NAME_SIZE)
  {
    memmove(&g_NewName[g_Cursor + 1], &g_NewName[g_Cursor], length - g_Cursor + 1);
    g_NewName[g_Cursor++] = tolower(key);
  }
}

static void HandleNameKey(int key)
{
  int length = strlen(g_NewName);
  switch (key)
  {
  case '\n':
    AcceptRename();
    break;
  case KEY_ESCAPE:
    g_IsRenaming = false;
    break;
  case '\b':
    EraseInName();
    break;
  case KEY_LEFT:
  case KEY_HOME:
    g_Cursor = (key == KEY_HOME || g_IsNameMarked) ? 0 : max(g_Cursor - 1, 0);
    g_IsNameMarked = false;
    break;
  case KEY_RIGHT:
  case KEY_END:
    g_Cursor = (key == KEY_END) ? length : g_IsNameMarked ? g_Cursor : min(g_Cursor + 1, length);
    g_IsNameMarked = false;
    break;
  default:
    if (key > ' ' && key < 127 && key != '/')
    {
      InsertInName(key);
    }
    break;
  }
  WINDOW_Invalidate(&g_FilesWindow);
}

// Goes to the next item whose name starts with a letter
static void SelectLetter(int letter)
{
  for (int i = 1; i <= g_ItemCount; i++)
  {
    int index = (g_Selected + i) % g_ItemCount;
    if (g_Items[index].Name[0] == tolower(letter))
    {
      Select(index);
      return;
    }
  }
}

static void MoveSelection(int amount)
{
  if (g_ItemCount > 0)
  {
    Select((g_Selected < 0) ? 0 : max(min(g_Selected + amount, g_ItemCount - 1), 0));
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  if (g_IsRenaming)
  {
    HandleNameKey(key);
    return;
  }

  switch (key)
  {
  case KEY_LEFT:
    MoveSelection(-1);
    break;
  case KEY_RIGHT:
    MoveSelection(1);
    break;
  case KEY_UP:
    MoveSelection(-GetColumns());
    break;
  case KEY_DOWN:
    MoveSelection(GetColumns());
    break;
  case KEY_PAGE_UP:
    MoveSelection(-GetColumns() * GetVisibleRows());
    break;
  case KEY_PAGE_DOWN:
    MoveSelection(GetColumns() * GetVisibleRows());
    break;
  case KEY_HOME:
    MoveSelection(-MAX_ITEMS);
    break;
  case KEY_END:
    MoveSelection(MAX_ITEMS);
    break;
  case '\n':
    OpenSelected();
    break;
  case '\b':
    GoToParent();
    break;
  case KEY_ESCAPE:
    Select(-1);
    break;
  case KEY_F2:
    StartRename();
    break;
  case KEY_DELETE:
    AskToDelete();
    break;
  case KEY_CTRL('x'):
  case KEY_CTRL('c'):
    PutInClipboard(key == KEY_CTRL('x'));
    break;
  case KEY_CTRL('v'):
    Paste();
    break;
  case KEY_CTRL('n'):
    Create(true);
    break;
  default:
    if (key > ' ' && key < 127)
    {
      SelectLetter(key);
    }
    break;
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
