#include "shell.h"
#include "commands.h"
#include "files.h"
#include "line_editor.h"
#include <core/ctype.h>
#include <core/string.h>
#include <mm/heap.h>
#include <process/process.h>
#include <stdio.h>
#include <version.h>

#define MAX_ARGS 32
#define MAX_CAPTURED_OUTPUT (128 * 1024)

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

// Understands "command arguments... [> file]" and ">> file"; see Run for pipes. Returns an error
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

// Programs are files in /bin, or anywhere else if the name contains a slash
static bool RunProgram(const ParsedCommand *command, ProcessInput input)
{
  const char *name = command->Argv[0];
  char path[FS_MAX_PATH];
  FAT_File file;
  const char *directory = (strchr(name, '/') != NULL) ? FILES_GetCurrentDirectory() : PROGRAMS_DIRECTORY;

  if (!FS_ResolvePath(directory, name, path) || !FS_Open(path, &file))
  {
    return false;
  }
  PROCESS_Run(path, command->Argc, (char **)command->Argv, input);
  return true;
}

static void Execute(ParsedCommand *command, ProcessInput input)
{
  if (!COMMANDS_Execute(command->Argc, command->Argv) && !RunProgram(command, input))
  {
    eprintf("%s: command not found. Type 'help' for a list of commands.\n", command->Argv[0]);
  }
}

// Runs commands separated by '|': the output of each one is the input of the next.
// The output of the last one can go to a file. The commands run one after the other,
// so everything has to fit in memory.
static void Run(char *line)
{
  ProcessInput input = {NULL, 0};
  char *inputBuffer = NULL;

  while (line != NULL)
  {
    ParsedCommand command;
    char *next = strchr(line, '|');
    if (next != NULL)
    {
      *next++ = '\0';
    }

    const char *error = Parse(line, &command);
    if (error == NULL && next != NULL && command.OutputPath != NULL)
    {
      error = "only the last command can write to a file";
    }
    if (error == NULL && command.Argc == 0 && (next != NULL || inputBuffer != NULL))
    {
      error = "missing command";
    }
    if (error != NULL)
    {
      eprintf("%s\n", error);
      break;
    }
    if (command.Argc == 0)
    {
      break; // empty line
    }

    if (next == NULL && command.OutputPath == NULL)
    {
      Execute(&command, input);
      break;
    }

    char *output = kmalloc(MAX_CAPTURED_OUTPUT);
    if (output == NULL)
    {
      eprintf("Not enough memory\n");
      break;
    }

    StartCapture(output, MAX_CAPTURED_OUTPUT);
    Execute(&command, input);
    size_t length = StopCapture();

    kfree(inputBuffer);
    inputBuffer = output;
    input = (ProcessInput){output, length};

    if (length > MAX_CAPTURED_OUTPUT)
    {
      eprintf("%s: too much output\n", command.Argv[0]);
      break;
    }
    if (command.OutputPath != NULL)
    {
      FILES_Write(command.OutputPath, output, length, command.Append);
    }
    line = next;
  }

  kfree(inputBuffer);
}

void SHELL_Run(void)
{
  char line[SHELL_MAX_LINE];

  for (;;)
  {
    LINE_Read(line, PrintPrompt);
    if (line[0] != '\0')
    {
      LINE_AddToHistory(line);
    }
    Run(line);
  }
}
