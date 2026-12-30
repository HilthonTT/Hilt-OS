#include "editor.h"
#include "text_buffer.h"
#include <core/minmax.h>
#include <drivers/console/console.h>
#include <drivers/keyboard.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <shell/statusbar.h>
#include <stdio.h>

#define LINE_NUMBER_WIDTH 5

#define STYLE_TEXT CONSOLE_COLOR(COLOR_TEXT, COLOR_BACKGROUND)
#define STYLE_LINE_NUMBER CONSOLE_COLOR(COLOR_MUTED, COLOR_BACKGROUND)
#define STYLE_CURRENT_LINE CONSOLE_COLOR(COLOR_ACCENT, COLOR_BACKGROUND)
#define STYLE_BAR CONSOLE_COLOR(COLOR_TEXT, COLOR_SURFACE)
#define STYLE_MESSAGE CONSOLE_COLOR(COLOR_ACCENT, COLOR_SURFACE)

typedef struct
{
  const char *Path;
  TextBuffer Buffer;
  int TopLine;      // first line on the screen
  int LeftColumn;   // first column on the screen
  const char *Message; // replaces the help at the bottom until the next key
} Editor;

// Returns NULL, or an error message
static const char *Load(Editor *editor)
{
  FAT_File file;
  if (!FS_Open(editor->Path, &file))
  {
    editor->Message = "New file"; // it is created when saving
    return NULL;
  }
  if (file.IsDirectory)
  {
    return "is a directory";
  }
  if (file.Size > TEXT_MAX_SIZE)
  {
    return "too big, the limit is 64 KB";
  }
  if (FAT_Read(&file, file.Size, editor->Buffer.Text) != file.Size)
  {
    return "read error";
  }
  editor->Buffer.Length = file.Size;
  return NULL;
}

static void Save(Editor *editor)
{
  FAT_Status status = FS_WriteFile(editor->Path, editor->Buffer.Text, editor->Buffer.Length);
  if (status == FAT_OK)
  {
    editor->Buffer.Modified = false;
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

  snprintf(title, sizeof(title), "%s%s", editor->Path, editor->Buffer.Modified ? " *" : "");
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
  int height = console->Height - CONSOLE_GetHeaderHeight() - 1; // the last one is the bar
  int cursorLine = TEXT_GetLineNumber(&editor->Buffer);
  int cursorColumn = TEXT_GetColumn(&editor->Buffer);

  // scroll to the cursor
  editor->TopLine = max(min(editor->TopLine, cursorLine), cursorLine - height + 1);
  editor->LeftColumn = max(min(editor->LeftColumn, cursorColumn), cursorColumn - width + 1);

  size_t position = 0;
  for (int line = 0; line < editor->TopLine; line++)
  {
    position = TEXT_GetLineEnd(&editor->Buffer, position) + 1;
  }

  for (int row = 0; row < height; row++)
  {
    int y = CONSOLE_GetHeaderHeight() + row;
    bool exists = position <= editor->Buffer.Length;
    size_t end = exists ? TEXT_GetLineEnd(&editor->Buffer, position) : position;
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
      char c = (exists && i < end) ? editor->Buffer.Text[i] : ' ';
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
                    CONSOLE_GetHeaderHeight() + cursorLine - editor->TopLine);
}

void EDITOR_Run(const char *path)
{
  Editor editor = {.Path = path, .Buffer = {.Text = kmalloc(TEXT_MAX_SIZE)}};

  if (editor.Buffer.Text == NULL)
  {
    eprintf("Not enough memory\n");
    return;
  }

  const char *error = Load(&editor);
  if (error != NULL)
  {
    eprintf("%s: %s\n", path, error);
    kfree(editor.Buffer.Text);
    return;
  }

  bool confirmed = false;
  for (;;)
  {
    Draw(&editor);
    int key = KEYBOARD_ReadKey(STATUSBAR_Update);
    editor.Message = NULL;

    if (key == KEY_CTRL('q'))
    {
      if (!editor.Buffer.Modified || confirmed)
      {
        break;
      }
      editor.Message = "Not saved! Press Ctrl+Q again to lose the changes";
      confirmed = true;
      continue;
    }
    confirmed = false;

    if (key == KEY_CTRL('s'))
    {
      Save(&editor);
    }
    else
    {
      TEXT_HandleKey(&editor.Buffer, key, CONSOLE_GetDriver()->Height - CONSOLE_GetHeaderHeight() - 2);
    }
  }

  CONSOLE_Clear();
  kfree(editor.Buffer.Text);
}
