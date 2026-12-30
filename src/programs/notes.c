#include <apps/text_buffer.h>
#include <hilt.h>
#include <window.h>

// A text editor, with a list of the notes: the text files of the main directory. It saves
// when it is closed, so nothing is lost.

#define WIDTH 568
#define HEIGHT 470
#define SIDEBAR_WIDTH 204
#define TEXT_X 24
#define TEXT_Y 18
#define LINE_HEIGHT 22
#define FOOTER_HEIGHT 54
#define MAX_NOTES 10
#define NOTES_DIRECTORY "/"
#define MAX_VISIBLE_LINE 1024 // characters

static DirectoryEntry g_Notes[MAX_NOTES];
static int g_NoteCount = 0;

static char g_Text[TEXT_MAX_SIZE];
static TextBuffer g_Buffer = {.Text = g_Text};
static char g_Path[EVENT_MAX_PATH] = "/notes.txt";
static bool g_IsLoaded = false;
static const char *g_Error = NULL;
static int g_FirstLine = 0;
static int g_ScrollX = 0; // in pixels
static int g_Width = WIDTH, g_Height = HEIGHT; // the window can change its size
static bool g_IsFocused = false;

// For files of the main directory, this is only the name
static const char *GetTitle(void)
{
  return (g_Path[0] == '/') ? g_Path + 1 : g_Path;
}

static int GetTextWidth(void)
{
  return g_Width - 2 * TEXT_X;
}

static int GetTextHeight(void)
{
  return g_Height - FOOTER_HEIGHT;
}

static int GetVisibleLines(void)
{
  return (GetTextHeight() - TEXT_Y) / LINE_HEIGHT;
}

static int GetCharacterWidth(char c) // in 1/64 of a pixel
{
  static uint16_t widths[256]; // asking the kernel every time would be slow
  uint16_t *width = &widths[(uint8_t)c];

  if (c == '\r')
  {
    return 0;
  }
  if (*width == 0)
  {
    char text[2] = {(c == '\t' || c == '\0') ? ' ' : c, '\0'};
    *width = SystemCall(SYSCALL_MEASURE_TEXT, FONT_NORMAL, (uint32_t)text, 0, 0) & 0xFFFF;
  }
  return *width;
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

static void DrawLine(size_t begin, size_t end, int y)
{
  char text[MAX_VISIBLE_LINE];
  size_t length = 0;
  int x = -g_ScrollX * 64;

  // what is at the left of the window doesn't have to be drawn
  while (begin < end && x + GetCharacterWidth(g_Buffer.Text[begin]) < 0)
  {
    x += GetCharacterWidth(g_Buffer.Text[begin++]);
  }
  for (size_t i = begin; i < end && length < sizeof(text) - 1; i++)
  {
    char c = g_Buffer.Text[i];
    if (c != '\r')
    {
      text[length++] = (c == '\t' || c == '\0') ? ' ' : c;
    }
  }
  text[length] = '\0';
  GFX_DrawText(TEXT_X + (x + 32) / 64, y, FONT_NORMAL, UI_TEXT, text);
}

static void DrawText(void)
{
  Rect clip = GFX_GetClip();
  GFX_SetClip((Rect){TEXT_X, 0, GetTextWidth() + 2, GetTextHeight()});

  size_t position = TEXT_FindLine(&g_Buffer, g_FirstLine);
  for (int i = 0; i < GetVisibleLines() && position <= g_Buffer.Length; i++)
  {
    size_t end = TEXT_GetLineEnd(&g_Buffer, position);
    int y = TEXT_Y + i * LINE_HEIGHT;

    DrawLine(position, end, y);
    if (g_IsFocused && g_Buffer.Cursor >= position && g_Buffer.Cursor <= end)
    {
      int x = TEXT_X - g_ScrollX + GetWidth(position, g_Buffer.Cursor);
      GFX_FillRect((Rect){x, y, 2, LINE_HEIGHT - 3}, UI_ACCENT);
    }
    position = end + 1;
  }
  GFX_SetClip(clip);
}

static void DrawFooter(void)
{
  char text[64];
  Rect button = GetSaveButton();

  snprintf(text, sizeof(text), "%lu characters%s", (unsigned long)g_Buffer.Length, g_Buffer.Modified ? ", not saved" : "");
  GFX_DrawTextLimited(TEXT_X, button.Y + 9, button.X - 2 * TEXT_X, FONT_SMALL, g_Error ? UI_ERROR : UI_MUTED, g_Error ? g_Error : text);
  CONTROL_DrawButton(button, g_Buffer.Modified ? BUTTON_PRIMARY : BUTTON_NORMAL, "Save");
}

// ---- List of notes ----

static bool IsNote(const char *name)
{
  size_t length = strlen(name);
  return length > 4 && strcmp(&name[length - 4], ".txt") == 0;
}

static void FindNotes(void)
{
  g_NoteCount = 0;
  for (uint32_t i = 0; g_NoteCount < MAX_NOTES && ReadDirectory(NOTES_DIRECTORY, i, &g_Notes[g_NoteCount]); i++)
  {
    const DirectoryEntry *entry = &g_Notes[g_NoteCount];
    g_NoteCount += IsNote(entry->Name) && !entry->IsDirectory;
  }
}

static void DrawNotes(void)
{
  Rect sidebar = GetSidebar(SIDEBAR_WIDTH, g_Height);
  for (int i = 0; i < g_NoteCount; i++)
  {
    CONTROL_DrawSidebarItem(sidebar, i, SYMBOL_DOCUMENT, g_Notes[i].Name, strcmp(g_Notes[i].Name, GetTitle()) == 0);
  }
  // after the last one
  CONTROL_DrawSidebarItem(sidebar, g_NoteCount, SYMBOL_PLUS, "New note", false);
}

// ---- Files ----

static void Load(void)
{
  int size = ReadFile(g_Path, g_Text, TEXT_MAX_SIZE);

  g_Error = NULL;
  if (size == -2)
  {
    g_Error = "This file can't be read";
  }
  else if (size > TEXT_MAX_SIZE)
  {
    g_Error = "This file is too big, the limit is 64 KB";
  }
  g_IsLoaded = g_Error == NULL;
  g_Buffer = (TextBuffer){.Text = g_Text, .Length = g_IsLoaded ? max(size, 0) : 0}; // it can be new
  g_FirstLine = 0;
  g_ScrollX = 0;
  SetWindowHeading(GetTitle());
}

// Only if something changed. False if it fails.
static bool Save(void)
{
  if (g_Buffer.Modified && g_IsLoaded)
  {
    if (!WriteFile(g_Path, g_Buffer.Text, g_Buffer.Length))
    {
      g_Error = "This file can't be saved. Is the disk full?";
      return false;
    }
    g_Error = NULL;
    g_Buffer.Modified = false;
    FindNotes(); // it could be a new one
  }
  return true;
}

static void Open(const char *path)
{
  if (Save())
  {
    snprintf(g_Path, sizeof(g_Path), "%s", path);
    Load();
  }
}

// Finds a name which isn't used
static void CreateNote(void)
{
  char path[32];
  char c;
  int number = 1;
  do
  {
    snprintf(path, sizeof(path), NOTES_DIRECTORY "note%d.txt", number++);
  } while (ReadFile(path, &c, sizeof(c)) != -1 && number < 1000);
  Open(path);
}

// ---- Events ----

static void OnSidebarClick(int x, int y)
{
  int index = CONTROL_FindSidebarItem(SIDEBAR_WIDTH, x, y);
  if (index >= 0 && index < g_NoteCount)
  {
    char path[32];
    snprintf(path, sizeof(path), NOTES_DIRECTORY "%s", g_Notes[index].Name);
    Open(path);
  }
  else if (index == g_NoteCount)
  {
    CreateNote();
  }
}

static void OnKey(int key)
{
  if (!g_IsLoaded)
  {
    return;
  }
  if (key == KEY_CTRL('s'))
  {
    Save();
  }
  else
  {
    g_Error = NULL;
    TEXT_HandleKey(&g_Buffer, key, GetVisibleLines() - 1);
    ScrollToCursor();
  }
}

static void OnClick(int x, int y)
{
  if (x < 0)
  {
    OnSidebarClick(x + SIDEBAR_WIDTH + WINDOW_GAP, y);
    return;
  }
  if (RECT_Contains(GetSaveButton(), x, y))
  {
    Save();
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
}

static void OnWheel(int amount)
{
  int lines = 1;
  for (size_t i = 0; i < g_Buffer.Length; i++)
  {
    lines += (g_Buffer.Text[i] == '\n');
  }
  g_FirstLine = max(min(g_FirstLine + 3 * amount, lines - GetVisibleLines()), 0);
}

// Returns false when the program has to end
static bool HandleEvent(const WindowEvent *event)
{
  switch (event->Kind)
  {
  case EVENT_RESIZE:
    g_Width = event->X;
    g_Height = event->Y;
    ScrollToCursor();
    break;
  case EVENT_FOCUS:
    g_IsFocused = event->Value;
    if (g_IsFocused)
    {
      FindNotes(); // another program could have changed them
    }
    break;
  case EVENT_KEY:
    OnKey(event->Value);
    break;
  case EVENT_CLICK:
    if (event->Value == 0)
    {
      OnClick(event->X, event->Y);
    }
    break;
  case EVENT_WHEEL:
    OnWheel(event->Value);
    break;
  case EVENT_OPEN:
    Open(event->Path);
    break;
  case EVENT_STYLE:
    break;
  case EVENT_CLOSE:
    return !Save(); // if it fails, stay open to show the error
  }
  return true;
}

int main(int argc, char **argv)
{
  WindowOptions options = {
      .Title = "Notes",
      .Width = WIDTH,
      .Height = HEIGHT,
      .SidebarWidth = SIDEBAR_WIDTH,
      .CanResize = true,
  };
  if (!CreateWindow(&options))
  {
    printf("Notes needs the desktop. Here you can use edit, for example: edit notes.txt\n");
    return 1;
  }

  if (argc > 1)
  {
    snprintf(g_Path, sizeof(g_Path), "%s", argv[1]);
  }
  FindNotes();
  Load();

  WindowEvent event;
  while (ReadEvent(&event, EVENT_WAIT_FOREVER) && HandleEvent(&event))
  {
    DrawText();
    DrawFooter();
    DrawNotes();
    ShowWindow();
  }
  return 0;
}
