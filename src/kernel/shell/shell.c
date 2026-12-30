#include "shell.h"
#include "commands.h"
#include "files.h"
#include "line_editor.h"
#include <core/ctype.h>
#include <core/string.h>
#include <mm/heap.h>
#include <stdio.h>
#include <version.h>

#define MAX_ARGS 32
#define MAX_REDIRECTED_OUTPUT (128 * 1024)

typedef struct
{
  int Argc;
  char *Argv[MAX_ARGS];
  const char *OutputPath; // NULL if the output isn't redirected to a file
  bool Append;
} ParsedCommand;

void SHELL_PrintHistory(void)
{
  LINE_PrintHistory();
}

static void PrintPrompt(void)
{
  cprintf(COLOR_ACCENT, OS_HOSTNAME);
  cprintf(COLOR_MUTED, ":%s", FILES_GetCurrentDirectory());
  printf("$ ");
}

// Returns the next word and moves the position after it; NULL at the end. The
// line is modified: the words get a null terminator.
static char *GetWord(char **position)
{
  char *c = *position;
  while (isspace(*c))
  {
    c++;
  }
  if (*c == '\0')
  {
    return NULL;
  }

  char *word = c;
  while (*c && !isspace(*c))
  {
    c++;
  }
  if (*c)
  {
    *c++ = '\0';
  }
  *position = c;
  return word;
}

// Understands "command arguments... [> file]" and ">> file". Returns an error
// message, or NULL.
static const char *Parse(char *line, ParsedCommand *commandOut)
{
  char *word;
  *commandOut = (ParsedCommand){0};

  while ((word = GetWord(&line)) != NULL)
  {
    if (commandOut->OutputPath != NULL)
    {
      return "nothing can follow the output file";
    }

    if (word[0] == '>')
    {
      commandOut->Append = (word[1] == '>');
      word += commandOut->Append ? 2 : 1;
      commandOut->OutputPath = *word ? word : GetWord(&line); // the space is optional
      if (commandOut->OutputPath == NULL)
      {
        return "missing output file";
      }
    }
    else if (commandOut->Argc < MAX_ARGS)
    {
      commandOut->Argv[commandOut->Argc++] = word;
    }
    else
    {
      return "too many arguments";
    }
  }

  return (commandOut->Argc == 0 && commandOut->OutputPath != NULL) ? "missing command" : NULL;
}

static void Execute(ParsedCommand *command)
{
  if (!COMMANDS_Execute(command->Argc, command->Argv))
  {
    eprintf("%s: command not found. Type 'help' for a list of commands.\n", command->Argv[0]);
  }
}

static void ExecuteToFile(ParsedCommand *command)
{
  char *output = kmalloc(MAX_REDIRECTED_OUTPUT);
  if (output == NULL)
  {
    eprintf("Not enough memory\n");
    return;
  }

  StartCapture(output, MAX_REDIRECTED_OUTPUT);
  Execute(command);
  size_t length = StopCapture();

  if (length > MAX_REDIRECTED_OUTPUT)
  {
    eprintf("%s: too much output\n", command->OutputPath);
  }
  else
  {
    FILES_Write(command->OutputPath, output, length, command->Append);
  }
  kfree(output);
}

void SHELL_Run(void)
{
  char line[SHELL_MAX_LINE];
  ParsedCommand command;

  for (;;)
  {
    LINE_Read(line, PrintPrompt);
    if (line[0] != '\0')
    {
      LINE_AddToHistory(line);
    }

    const char *error = Parse(line, &command);
    if (error != NULL)
    {
      eprintf("%s\n", error);
    }
    else if (command.OutputPath != NULL)
    {
      ExecuteToFile(&command);
    }
    else if (command.Argc > 0)
    {
      Execute(&command);
    }
  }
}
