#include "../controls.h"
#include "apps.h"
#include <apps/text_buffer.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/keyboard.h>
#include <fs/filesystem.h>
#include <stddef.h>
#include <stdio.h>

// A text editor, with a list of the notes: the text files of the main directory. It saves
// when it is closed, so nothing is lost.

#define WIDTH 780
#define HEIGHT 500
#define SIDEBAR_WIDTH 204
#define TEXT_X 24
#define TEXT_Y 6
#define LINE_HEIGHT 22
#define FOOTER_HEIGHT 54
#define MAX_NOTES 10
#define NOTES_DIRECTORY "/"

static char g_Notes[MAX_NOTES][FAT_NAME_SIZE]; // their names
static int g_NoteCount = 0;
static uint32_t g_ChangeCount; // of the file system, when they were read

static TextBuffer g_Buffer;
static char g_Path[FS_MAX_PATH] = "/notes.txt";
static bool g_IsLoaded = false;
static const char *g_Error = NULL;
static int g_FirstLine = 0;
static int g_ScrollX = 0; // in pixels

static void Draw(Window *window, Rect content);
static void DrawSidebar(Window *window, Rect sidebar);
static void OnOpen(void);
static void OnSidebarClick(int x, int y);
static void OnTick(void);
static void ScrollToCursor(void);
static void OnClick(int x, int y);
static void OnWheel(int amount);
static void OnKey(int key);

Window g_NotesWindow = {
    .Title = "Notes",
    .Heading = g_Path + 1,
    .Frame = {400, 120, WIDTH, HEIGHT},
    .SidebarWidth = SIDEBAR_WIDTH,
    .CanMaximize = true,
    .DrawSidebar = DrawSidebar,
    .OnSidebarClick = OnSidebarClick,
    .OnResize = ScrollToCursor,
    .OnTick = OnTick,
    .Draw = Draw,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnWheel = OnWheel,
    .OnKey = OnKey,
    .OnClose = NOTES_Save,
};

bool NOTES_Initialize(void)
{
  return TEXT_Initialize(&g_Buffer);
}

// The window can change its size
static int GetTextWidth(void)
{
  return WINDOW_GetContent(&g_NotesWindow).Width - 2 * TEXT_X;
}

static int GetTextHeight(void)
{
  return WINDOW_GetContent(&g_NotesWindow).Height - FOOTER_HEIGHT;
}

static int GetVisibleLines(void)
{
  return (GetTextHeight() - TEXT_Y) / LINE_HEIGHT;
}

static int GetCharacterWidth(char c) // in 1/64 of a pixel
{
  return (c == '\r') ? 0 : FONT_GetGlyph(FONT_NORMAL, (c == '\t') ? ' ' : c)->Advance;
}

static int GetWidth(size_t begin, size_t end)
{
  int width = 0;
  for (size_t i = begin; i < end; i++)
  {
    width += GetCharacterWidth(g_Buffer.Text[i]);
  }
  return width / 64;
}

static void ScrollToCursor(void)
{
  int line = TEXT_GetLineNumber(&g_Buffer);
  int x = GetWidth(TEXT_GetLineStart(&g_Buffer, g_Buffer.Cursor), g_Buffer.Cursor);

  g_FirstLine = max(min(g_FirstLine, line), line - GetVisibleLines() + 1);
  g_ScrollX = max(min(g_ScrollX, x), x - GetTextWidth() + 2);
}

static Rect GetSaveButton(void)
{
  return (Rect){GetTextWidth() + 2 * TEXT_X - 100, GetTextHeight() + 8, 84, 34};
}

static void DrawText(Rect content)
{
  Rect clip = GFX_GetClip();
  GFX_SetClip(RECT_Intersect(clip, (Rect){content.X + TEXT_X, content.Y, GetTextWidth() + 2, GetTextHeight()}));

  size_t position = TEXT_FindLine(&g_Buffer, g_FirstLine);
  for (int i = 0; i < GetVisibleLines() && position <= g_Buffer.Length; i++)
  {
    size_t end = TEXT_GetLineEnd(&g_Buffer, position);
    int x = (content.X + TEXT_X - g_ScrollX) * 64 + 32;
    int y = content.Y + TEXT_Y + i * LINE_HEIGHT;

    for (size_t j = position; j <= end; j++)
    {
      if (j == g_Buffer.Cursor && WINDOW_IsFocused(&g_NotesWindow))
      {
        GFX_FillRect((Rect){x >> 6, y, 2, LINE_HEIGHT - 3}, UI_ACCENT);
      }
      if (j < end && x >> 6 < content.X + content.Width)
      {
        char character[2] = {(g_Buffer.Text[j] == '\t') ? ' ' : g_Buffer.Text[j], '\0'};
        if (g_Buffer.Text[j] != '\r')
        {
          GFX_DrawText(x >> 6, y, FONT_NORMAL, UI_TEXT, character);
        }
        x += GetCharacterWidth(g_Buffer.Text[j]);
      }
    }
    position = end + 1;
  }
  GFX_SetClip(clip);
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  char text[FS_MAX_PATH + 32];

  DrawText(content);

  if (g_Error != NULL)
  {
    snprintf(text, sizeof(text), "%s", g_Error);
  }
  else
  {
    snprintf(text, sizeof(text), "%lu characters%s", (unsigned long)g_Buffer.Length, g_Buffer.Modified ? ", not saved" : "");
  }
  Rect button = GetSaveButton();
  GFX_DrawTextLimited(content.X + TEXT_X, content.Y + button.Y + 9, button.X - 2 * TEXT_X, FONT_SMALL, g_Error ? UI_ERROR : UI_MUTED, text);
  CONTROL_DrawButton(CONTROL_Place(content, button), g_Buffer.Modified ? BUTTON_PRIMARY : BUTTON_NORMAL, "Save");
}

// ---- List of notes ----

static bool IsNote(const char *name)
{
  size_t length = strlen(name);
  return length > 4 && strcmp(&name[length - 4], ".txt") == 0;
}

static void FindNotes(void)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;

  g_NoteCount = 0;
  g_ChangeCount = FS_GetChangeCount();
  if (!FS_Open(NOTES_DIRECTORY, &directory))
  {
    return;
  }
  while (g_NoteCount < MAX_NOTES && FAT_ReadEntry(&directory, &entry))
  {
    char *name = g_Notes[g_NoteCount];
    FAT_GetEntryName(&entry, name);
    g_NoteCount += IsNote(name) && !(entry.Attributes & FAT_ATTRIBUTE_DIRECTORY);
  }
}

static void OnTick(void)
{
  if (g_ChangeCount != FS_GetChangeCount())
  {
    FindNotes();
    WINDOW_Invalidate(&g_NotesWindow);
  }
}

static void DrawSidebar(Window *window, Rect sidebar)
{
  (void)window;
  for (int i = 0; i < g_NoteCount; i++)
  {
    CONTROL_DrawSidebarItem(sidebar, i, SYMBOL_DOCUMENT, 0xFFF2A516, g_Notes[i], strcmp(g_Notes[i], g_Path + 1) == 0);
  }
  // after the last one
  CONTROL_DrawSidebarItem(sidebar, g_NoteCount, SYMBOL_PLUS, 0xFF7C7E88, "New note", false);
}

// Finds a name which isn't used
static void CreateNote(void)
{
  char path[FS_MAX_PATH];
  FAT_File file;
  int number = 1;
  do
  {
    snprintf(path, sizeof(path), NOTES_DIRECTORY "note%d.txt", number++);
  } while (FS_Open(path, &file) && number < 1000);
  NOTES_OpenFile(path);
}

static void OnSidebarClick(int x, int y)
{
  int index = CONTROL_FindSidebarItem(SIDEBAR_WIDTH, x, y);
  if (index >= 0 && index < g_NoteCount)
  {
    char path[FS_MAX_PATH];
    snprintf(path, sizeof(path), NOTES_DIRECTORY "%s", g_Notes[index]);
    NOTES_OpenFile(path);
  }
  else if (index == g_NoteCount)
  {
    CreateNote();
  }
}

// ---- Files ----

static void Load(void)
{
  g_Error = TEXT_Load(&g_Buffer, g_Path);
  g_IsLoaded = g_Error == NULL;
  g_FirstLine = 0;
  g_ScrollX = 0;
}

static void OnOpen(void)
{
  FindNotes();
  if (!g_Buffer.Modified)
  {
    Load(); // something else could have changed it
  }
}

bool NOTES_Save(void)
{
  if (!g_Buffer.Modified || !g_IsLoaded)
  {
    return true;
  }
  g_Error = TEXT_Save(&g_Buffer, g_Path);
  WINDOW_Invalidate(&g_NotesWindow);
  return g_Error == NULL;
}

void NOTES_OpenFile(const char *path)
{
  if (NOTES_Save())
  {
    strcpy(g_Path, path);
    Load();
  }
  WINDOW_Open(&g_NotesWindow);
  WINDOW_Invalidate(&g_NotesWindow);
}

static void OnKey(int key)
{
  if (!g_IsLoaded)
  {
    return;
  }
  if (key == KEY_CTRL('s'))
  {
    NOTES_Save();
  }
  else
  {
    g_Error = NULL;
    TEXT_HandleKey(&g_Buffer, key, GetVisibleLines() - 1);
    ScrollToCursor();
  }
  WINDOW_Invalidate(&g_NotesWindow);
}

static void OnClick(int x, int y)
{
  if (RECT_Contains(GetSaveButton(), x, y))
  {
    NOTES_Save();
    return;
  }
  if (y >= GetTextHeight())
  {
    return;
  }

  // the character which is under the mouse
  size_t position = TEXT_FindLine(&g_Buffer, g_FirstLine + max(y - TEXT_Y, 0) / LINE_HEIGHT);
  size_t end = TEXT_GetLineEnd(&g_Buffer, position);
  int remaining = (x - TEXT_X + g_ScrollX) * 64;
  while (position < end && remaining > GetCharacterWidth(g_Buffer.Text[position]) / 2)
  {
    remaining -= GetCharacterWidth(g_Buffer.Text[position]);
    position++;
  }
  TEXT_SetCursor(&g_Buffer, position);
  WINDOW_Invalidate(&g_NotesWindow);
}

static void OnWheel(int amount)
{
  int lines = 1;
  for (size_t i = 0; i < g_Buffer.Length; i++)
  {
    lines += (g_Buffer.Text[i] == '\n');
  }
  g_FirstLine = max(min(g_FirstLine + 3 * amount, lines - GetVisibleLines()), 0);
  WINDOW_Invalidate(&g_NotesWindow);
}
