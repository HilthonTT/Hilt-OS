#include "shell.h"
#include "commands.h"
#include <core/ctype.h>
#include <core/string.h>
#include <drivers/console/console.h>
#include <drivers/keyboard.h>
#include <stdio.h>

#define MAX_LINE 128 // including the null terminator
#define MAX_ARGS 16
#define HISTORY_SIZE 16

// Ring buffer with the last commands; g_HistoryCount is the total number of them
static char g_History[HISTORY_SIZE][MAX_LINE];
static unsigned g_HistoryCount = 0;

static void PrintPrompt(void)
{
  cprintf(CONSOLE_COLOR(COLOR_LIGHT_GREEN, COLOR_BLACK), "nanobyte");
  printf(":");
  cprintf(CONSOLE_COLOR(COLOR_LIGHT_BLUE, COLOR_BLACK), "%s", COMMANDS_GetCurrentDirectory());
  printf("$ ");
}

static void AddToHistory(const char *line)
{
  if (g_HistoryCount > 0 && strcmp(line, g_History[(g_HistoryCount - 1) % HISTORY_SIZE]) == 0)
  {
    return; // don't repeat the last command
  }

  strcpy(g_History[g_HistoryCount % HISTORY_SIZE], line);
  g_HistoryCount++;
}

static void EraseCharacters(size_t count)
{
  for (size_t i = 0; i < count; i++)
  {
    puts("\b \b");
  }
}

static size_t ReplaceLine(char *line, size_t length, const char *newLine)
{
  EraseCharacters(length);
  strcpy(line, newLine);
  puts(line);
  return strlen(line);
}

static void ReadLine(char lineOut[MAX_LINE])
{
  size_t length = 0;
  unsigned historyPos = g_HistoryCount;
  unsigned oldestPos = (g_HistoryCount > HISTORY_SIZE) ? g_HistoryCount - HISTORY_SIZE : 0;

  for (;;)
  {
    int key = KEYBOARD_ReadKey();

    switch (key)
    {
    case '\n':
      lineOut[length] = '\0';
      putc('\n');
      return;

    case '\b':
      if (length > 0)
      {
        length--;
        EraseCharacters(1);
      }
      break;

    case KEY_CTRL('c'):
      puts("^C\n");
      lineOut[0] = '\0';
      return;

    case KEY_UP:
      if (historyPos > oldestPos)
      {
        historyPos--;
        length = ReplaceLine(lineOut, length, g_History[historyPos % HISTORY_SIZE]);
      }
      break;

    case KEY_DOWN:
      if (historyPos < g_HistoryCount)
      {
        historyPos++;
        length = ReplaceLine(lineOut, length,
                             (historyPos < g_HistoryCount) ? g_History[historyPos % HISTORY_SIZE] : "");
      }
      break;

    default:
      if (key <= '~' && isprint(key) && length < MAX_LINE - 1)
      {
        lineOut[length++] = key;
        putc(key);
      }
      break;
    }
  }
}

// Splits a line in place
static int ParseArguments(char *line, char *argv[MAX_ARGS])
{
  int argc = 0;

  while (argc < MAX_ARGS)
  {
    while (isspace(*line))
    {
      *line++ = '\0';
    }
    if (*line == '\0')
    {
      break;
    }

    argv[argc++] = line;
    while (*line && !isspace(*line))
    {
      line++;
    }
  }

  return argc;
}

void SHELL_Run(void)
{
  char line[MAX_LINE];
  char *argv[MAX_ARGS];

  for (;;)
  {
    PrintPrompt();
    ReadLine(line);

    if (line[0] != '\0')
    {
      AddToHistory(line);
    }

    int argc = ParseArguments(line, argv);
    if (argc > 0 && !COMMANDS_Execute(argc, argv))
    {
      printf("%s: command not found. Type 'help' for a list of commands.\n", argv[0]);
    }
  }
}
