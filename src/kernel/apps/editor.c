#include "editor.h"
#include <core/memory.h>
#include <core/minmax.h>
#include <drivers/console/console.h>
#include <drivers/keyboard.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <shell/statusbar.h>
#include <stdio.h>

#define MAX_FILE_SIZE (64 * 1024)
#define TAB_WIDTH 2 // the tab key inserts spaces
#define LINE_NUMBER_WIDTH 5

#define STYLE_TEXT CONSOLE_COLOR(COLOR_TEXT, COLOR_BACKGROUND)
#define STYLE_LINE_NUMBER CONSOLE_COLOR(COLOR_MUTED, COLOR_BACKGROUND)
#define STYLE_CURRENT_LINE CONSOLE_COLOR(COLOR_ACCENT, COLOR_BACKGROUND)
#define STYLE_BAR CONSOLE_COLOR(COLOR_TEXT, COLOR_SURFACE)
#define STYLE_MESSAGE CONSOLE_COLOR(COLOR_ACCENT, COLOR_SURFACE)

typedef struct
{
  const char *Path;
  char *Text;
  size_t Length;
  size_t Cursor;
  int WantedColumn; // where the cursor goes when moving to a longer line
  int TopLine;      // first line on the screen
  int LeftColumn;   // first column on the screen
  bool Modified;
  const char *Message; // replaces the help at the bottom until the next key
} Editor;

static size_t GetLineStart(const Editor *editor, size_t position)
{
  while (position > 0 && editor->Text[position - 1] != '\n')
  {
    position--;
  }
  return position;
}

static size_t GetLineEnd(const Editor *editor, size_t position)
{
  while (position < editor->Length && editor->Text[position] != '\n')
  {
    position++;
  }
  return position;
}

static int GetColumn(const Editor *editor)
{
  return editor->Cursor - GetLineStart(editor, editor->Cursor);
}

static int GetLineNumber(const Editor *editor)
{
  int line = 0;
  for (size_t i = 0; i < editor->Cursor; i++)
  {
    line += (editor->Text[i] == '\n');
  }
  return line;
}

static void Insert(Editor *editor, char c)
{
  if (editor->Length >= MAX_FILE_SIZE)
  {
    editor->Message = "The file is too big";
    return;
  }

  char *position = &editor->Text[editor->Cursor];
  memmove(position + 1, position, editor->Length - editor->Cursor);
  *position = c;
  editor->Length++;
  editor->Cursor++;
  editor->Modified = true;
}

static void Delete(Editor *editor)
{
  if (editor->Cursor < editor->Length)
  {
    char *position = &editor->Text[editor->Cursor];
    editor->Length--;
    memmove(position, position + 1, editor->Length - editor->Cursor);
    editor->Modified = true;
  }
}

static void MoveVertically(Editor *editor, int lines)
{
  size_t start = GetLineStart(editor, editor->Cursor);

  for (; lines < 0 && start > 0; lines++)
  {
    start = GetLineStart(editor, start - 1);
  }
  for (; lines > 0 && GetLineEnd(editor, start) < editor->Length; lines--)
  {
    start = GetLineEnd(editor, start) + 1;
  }

  editor->Cursor = min(start + editor->WantedColumn, GetLineEnd(editor, start));
}

static void Save(Editor *editor)
{
  FAT_Status status = FS_WriteFile(editor->Path, editor->Text, editor->Length);
  if (status == FAT_OK)
  {
    editor->Modified = false;
    editor->Message = "Saved";
  }
  else
  {
    editor->Message = FS_GetErrorMessage(status);
  }
}

static void DrawBottomBar(const Editor *editor, int line, int column)
{
  const ConsoleDriver *console = CONSOLE_GetDriver();
  int y = console->Height - 1;
  char position[32];
  char title[64];

  snprintf(title, sizeof(title), "%s%s", editor->Path, editor->Modified ? " *" : "");
  snprintf(position, sizeof(position), "%d:%d", line + 1, column + 1);

  // path, message or help, and position
  int titleWidth = console->Width / 3;
  int positionWidth = 10;
  int helpWidth = console->Width - titleWidth - positionWidth;
  const char *help = editor->Message ? editor->Message : "Ctrl+S  Save    Ctrl+Q  Quit";

  CONSOLE_SetText(0, y, titleWidth, title, STYLE_BAR);
  CONSOLE_SetText(titleWidth, y, helpWidth, help, editor->Message ? STYLE_MESSAGE : STYLE_BAR);
  CONSOLE_SetText(titleWidth + helpWidth, y, positionWidth, position, STYLE_BAR);
}

static void Draw(Editor *editor)
{
  const ConsoleDriver *console = CONSOLE_GetDriver();
  int width = console->Width - LINE_NUMBER_WIDTH;
  int height = console->Height - CONSOLE_HEADER_HEIGHT - 1; // the last one is the bar
  int cursorLine = GetLineNumber(editor);
  int cursorColumn = GetColumn(editor);

  // scroll to the cursor
  editor->TopLine = max(min(editor->TopLine, cursorLine), cursorLine - height + 1);
  editor->LeftColumn = max(min(editor->LeftColumn, cursorColumn), cursorColumn - width + 1);

  size_t position = 0;
  for (int line = 0; line < editor->TopLine; line++)
  {
    position = GetLineEnd(editor, position) + 1;
  }

  for (int row = 0; row < height; row++)
  {
    int y = CONSOLE_HEADER_HEIGHT + row;
    bool exists = position <= editor->Length;
    size_t end = exists ? GetLineEnd(editor, position) : position;
    char number[LINE_NUMBER_WIDTH + 1] = "";

    if (exists)
    {
      snprintf(number, sizeof(number), "%4d", editor->TopLine + row + 1);
    }
    CONSOLE_SetText(0, y, LINE_NUMBER_WIDTH, number,
                    (editor->TopLine + row == cursorLine) ? STYLE_CURRENT_LINE : STYLE_LINE_NUMBER);

    for (int x = 0; x < width; x++)
    {
      size_t i = position + editor->LeftColumn + x;
      char c = (exists && i < end) ? editor->Text[i] : ' ';
      if (c == '\t' || c == '\r')
      {
        c = ' ';
      }
      CONSOLE_SetCell(LINE_NUMBER_WIDTH + x, y, c, STYLE_TEXT);
    }
    position = end + 1;
  }

  DrawBottomBar(editor, cursorLine, cursorColumn);
  CONSOLE_SetCursor(LINE_NUMBER_WIDTH + cursorColumn - editor->LeftColumn,
                    CONSOLE_HEADER_HEIGHT + cursorLine - editor->TopLine);
}

static void HandleKey(Editor *editor, int key)
{
  int page = CONSOLE_GetDriver()->Height - CONSOLE_HEADER_HEIGHT - 2;

  switch (key)
  {
  case KEY_UP:
    MoveVertically(editor, -1);
    return; // without changing the wanted column
  case KEY_DOWN:
    MoveVertically(editor, 1);
    return;
  case KEY_PAGE_UP:
    MoveVertically(editor, -page);
    return;
  case KEY_PAGE_DOWN:
    MoveVertically(editor, page);
    return;

  case KEY_LEFT:
    if (editor->Cursor > 0)
    {
      editor->Cursor--;
    }
    break;
  case KEY_RIGHT:
    if (editor->Cursor < editor->Length)
    {
      editor->Cursor++;
    }
    break;
  case KEY_HOME:
    editor->Cursor = GetLineStart(editor, editor->Cursor);
    break;
  case KEY_END:
    editor->Cursor = GetLineEnd(editor, editor->Cursor);
    break;

  case KEY_DELETE:
    Delete(editor);
    break;
  case '\b':
    if (editor->Cursor > 0)
    {
      editor->Cursor--;
      Delete(editor);
    }
    break;
  case '\t':
    for (int i = 0; i < TAB_WIDTH; i++)
    {
      Insert(editor, ' ');
    }
    break;
  case KEY_CTRL('s'):
    Save(editor);
    break;

  default:
    if (key == '\n' || (key >= ' ' && key <= '~'))
    {
      Insert(editor, key);
    }
    break;
  }

  editor->WantedColumn = GetColumn(editor);
}

static bool Load(Editor *editor)
{
  FAT_File file;

  if (!FS_Open(editor->Path, &file))
  {
    editor->Message = "New file";
    return true;
  }
  if (file.IsDirectory)
  {
    eprintf("%s: is a directory\n", editor->Path);
    return false;
  }
  if (file.Size > MAX_FILE_SIZE)
  {
    eprintf("%s: too big, the limit is %d KB\n", editor->Path, MAX_FILE_SIZE / 1024);
    return false;
  }

  editor->Length = FAT_Read(&file, file.Size, editor->Text);
  if (editor->Length != file.Size)
  {
    eprintf("%s: read error\n", editor->Path);
    return false;
  }
  return true;
}

void EDITOR_Run(const char *path)
{
  Editor editor = {.Path = path, .Text = kmalloc(MAX_FILE_SIZE)};

  if (editor.Text == NULL)
  {
    eprintf("Not enough memory\n");
    return;
  }

  if (Load(&editor))
  {
    bool confirmed = false;
    for (;;)
    {
      Draw(&editor);
      int key = KEYBOARD_ReadKey(STATUSBAR_Update);
      editor.Message = NULL;

      if (key == KEY_CTRL('q'))
      {
        if (!editor.Modified || confirmed)
        {
          break;
        }
        editor.Message = "Not saved! Press Ctrl+Q again to lose the changes";
        confirmed = true;
        continue;
      }
      confirmed = false;
      HandleKey(&editor, key);
    }
    CONSOLE_Clear();
  }

  kfree(editor.Text);
}
