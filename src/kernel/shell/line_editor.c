#include "line_editor.h"
#include "commands.h"
#include "files.h"
#include "statusbar.h"
#include <core/memory.h>
#include <core/string.h>
#include <drivers/keyboard.h>
#include <stdio.h>

#define HISTORY_SIZE 16
#define MAX_NAME 16 // of commands and files, including a '/' or space after them

typedef struct
{
  char Text[SHELL_MAX_LINE];
  size_t Length;
  size_t Cursor;
  void (*PrintPrompt)(void);
} Line;

// Ring buffer with the last commands; g_HistoryCount is the total number of them
static char g_History[HISTORY_SIZE][SHELL_MAX_LINE];
static unsigned g_HistoryCount = 0;

static Line *g_Line = NULL; // the one which is being written, while it waits for a key

bool LINE_IsWaiting(void)
{
  return g_Line != NULL && g_Line->Length == 0;
}

bool LINE_IsReading(void)
{
  return g_Line != NULL;
}

static unsigned GetOldestHistory(void)
{
  return (g_HistoryCount > HISTORY_SIZE) ? g_HistoryCount - HISTORY_SIZE : 0;
}

void LINE_AddToHistory(const char *line)
{
  if (g_HistoryCount > 0 && strcmp(line, g_History[(g_HistoryCount - 1) % HISTORY_SIZE]) == 0)
  {
    return; // don't repeat the last command
  }

  strcpy(g_History[g_HistoryCount % HISTORY_SIZE], line);
  g_HistoryCount++;
}

void LINE_PrintHistory(void)
{
  for (unsigned i = GetOldestHistory(); i < g_HistoryCount; i++)
  {
    cprintf(COLOR_MUTED, "%5u  ", i + 1);
    printf("%s\n", g_History[i % HISTORY_SIZE]);
  }
}

// ---- Editing ----

static void MoveCursor(Line *line, size_t position)
{
  while (line->Cursor > position)
  {
    putc('\b');
    line->Cursor--;
  }
  while (line->Cursor < position)
  {
    putc(line->Text[line->Cursor++]); // it doesn't change, so this just moves
  }
}

// Prints the text after the cursor, and spaces to erase what was there
static void PrintRest(Line *line, size_t erasedCount)
{
  size_t position = line->Cursor;
  MoveCursor(line, line->Length);

  for (size_t i = 0; i < erasedCount; i++)
  {
    putc(' ');
  }
  for (size_t i = 0; i < erasedCount; i++)
  {
    putc('\b');
  }
  MoveCursor(line, position);
}

static void InsertText(Line *line, const char *text, size_t length)
{
  if (line->Length + length >= SHELL_MAX_LINE)
  {
    return;
  }

  char *position = &line->Text[line->Cursor];
  memmove(position + length, position, line->Length - line->Cursor);
  memcpy(position, text, length);
  line->Length += length;

  MoveCursor(line, line->Cursor + length);
  PrintRest(line, 0);
}

static void DeleteCharacter(Line *line)
{
  if (line->Cursor < line->Length)
  {
    char *position = &line->Text[line->Cursor];
    line->Length--;
    memmove(position, position + 1, line->Length - line->Cursor);
    PrintRest(line, 1);
  }
}

static void ReplaceText(Line *line, const char *text)
{
  size_t oldLength = line->Length;

  MoveCursor(line, 0);
  line->Length = 0;
  PrintRest(line, oldLength);
  InsertText(line, text, strlen(text));
}

// After something else was printed
static void PrintAgain(Line *line)
{
  size_t cursor = line->Cursor;
  line->PrintPrompt();
  line->Cursor = 0;
  MoveCursor(line, line->Length);
  MoveCursor(line, cursor);
}

void LINE_Interrupt(void)
{
  if (g_Line != NULL)
  {
    putc('\n');
  }
}

void LINE_Resume(void)
{
  if (g_Line != NULL)
  {
    PrintAgain(g_Line);
  }
}

// ---- Completion ----

typedef struct
{
  const char *Prefix;
  size_t PrefixLength;
  bool IsListing; // print the names
  int Count;
  char Common[MAX_NAME]; // what all the names have in common
} Completion;

static void AddCandidate(Completion *completion, const char *name, char suffix)
{
  char candidate[MAX_NAME];
  size_t length = strlen(name);

  if (length < completion->PrefixLength ||
      memcmp(name, completion->Prefix, completion->PrefixLength) != 0)
  {
    return;
  }

  memcpy(candidate, name, length);
  candidate[length] = suffix;
  candidate[length + 1] = '\0';

  if (completion->IsListing)
  {
    printf("%-14s", candidate);
  }

  if (completion->Count++ == 0)
  {
    strcpy(completion->Common, candidate);
    return;
  }

  size_t i = 0;
  while (candidate[i] != '\0' && candidate[i] == completion->Common[i])
  {
    i++;
  }
  completion->Common[i] = '\0';
}

static void AddFiles(Completion *completion, const char *directory);

static void AddCommands(Completion *completion)
{
  const char *name;
  for (int i = 0; (name = COMMANDS_GetName(i)) != NULL; i++)
  {
    AddCandidate(completion, name, ' ');
  }
  AddFiles(completion, PROGRAMS_DIRECTORY);
}

static void AddFiles(Completion *completion, const char *directory)
{
  char path[FS_MAX_PATH];
  FAT_File file;
  FAT_DirectoryEntry entry;

  if (!FS_ResolvePath(FILES_GetCurrentDirectory(), directory, path) || !FS_Open(path, &file))
  {
    return;
  }

  while (FAT_ReadEntry(&file, &entry))
  {
    char name[FAT_NAME_SIZE];
    FAT_GetEntryName(&entry, name);

    if (name[0] != '.')
    {
      AddCandidate(completion, name, (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) ? '/' : ' ');
    }
  }
}

// What is between words, or between commands
static bool IsSeparator(char c)
{
  return strchr(" \"|;>", c) != NULL;
}

static void Complete(Line *line)
{
  // find the word before the cursor, and the part of it after the last slash
  size_t wordStart = line->Cursor;
  while (wordStart > 0 && !IsSeparator(line->Text[wordStart - 1]))
  {
    wordStart--;
  }
  size_t nameStart = line->Cursor;
  while (nameStart > wordStart && line->Text[nameStart - 1] != '/')
  {
    nameStart--;
  }

  // commands are the first word of the line, or the first one after a '|' or ';'
  size_t previous = wordStart;
  while (previous > 0 && line->Text[previous - 1] == ' ')
  {
    previous--;
  }
  bool isCommand = nameStart == wordStart && (previous == 0 || line->Text[previous - 1] == '|' || line->Text[previous - 1] == ';');

  char directory[SHELL_MAX_LINE];
  memcpy(directory, &line->Text[wordStart], nameStart - wordStart);
  directory[nameStart - wordStart] = '\0';

  Completion completion = {
      .Prefix = &line->Text[nameStart],
      .PrefixLength = line->Cursor - nameStart,
  };

  size_t cursor = line->Cursor;

  // the first time only find out what the names have in common
  for (int pass = 0; pass < 2; pass++)
  {
    completion.Count = 0;
    if (isCommand)
    {
      AddCommands(&completion);
    }
    else
    {
      AddFiles(&completion, directory);
    }

    size_t commonLength = strlen(completion.Common);
    if (completion.IsListing || completion.Count == 0)
    {
      break;
    }
    if (commonLength > completion.PrefixLength)
    {
      InsertText(line, &completion.Common[completion.PrefixLength], commonLength - completion.PrefixLength);
      return;
    }

    // nothing to add: show the names
    MoveCursor(line, line->Length);
    putc('\n');
    completion.IsListing = true;
  }

  if (completion.IsListing)
  {
    putc('\n');
    line->Cursor = cursor;
    PrintAgain(line);
  }
}

// ---- Keys ----

void LINE_Read(char lineOut[SHELL_MAX_LINE], void (*printPrompt)(void))
{
  Line line = {.PrintPrompt = printPrompt};
  unsigned historyPos = g_HistoryCount;

  printPrompt();

  for (;;)
  {
    g_Line = &line;
    int key = KEYBOARD_ReadKey(STATUSBAR_Update);
    g_Line = NULL;

    switch (key)
    {
    case '\n':
      MoveCursor(&line, line.Length);
      putc('\n');
      memcpy(lineOut, line.Text, line.Length);
      lineOut[line.Length] = '\0';
      return;

    case KEY_CTRL('c'):
      MoveCursor(&line, line.Length);
      puts("^C\n");
      lineOut[0] = '\0';
      return;

    case KEY_CTRL('l'):
      CONSOLE_Clear();
      PrintAgain(&line);
      break;

    case '\t':
      Complete(&line);
      break;

    case '\b':
      if (line.Cursor > 0)
      {
        MoveCursor(&line, line.Cursor - 1);
        DeleteCharacter(&line);
      }
      break;
    case KEY_DELETE:
      DeleteCharacter(&line);
      break;

    case KEY_LEFT:
      if (line.Cursor > 0)
      {
        MoveCursor(&line, line.Cursor - 1);
      }
      break;
    case KEY_RIGHT:
      if (line.Cursor < line.Length)
      {
        MoveCursor(&line, line.Cursor + 1);
      }
      break;
    case KEY_HOME:
      MoveCursor(&line, 0);
      break;
    case KEY_END:
      MoveCursor(&line, line.Length);
      break;

    case KEY_UP:
      if (historyPos > GetOldestHistory())
      {
        historyPos--;
        ReplaceText(&line, g_History[historyPos % HISTORY_SIZE]);
      }
      break;
    case KEY_DOWN:
      if (historyPos < g_HistoryCount)
      {
        historyPos++;
        ReplaceText(&line, (historyPos < g_HistoryCount) ? g_History[historyPos % HISTORY_SIZE] : "");
      }
      break;

    default:
      if (key >= ' ' && key <= '~')
      {
        char c = key;
        InsertText(&line, &c, 1);
      }
      break;
    }
  }
}
