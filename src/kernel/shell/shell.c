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

// ---- Parsing ----

// Finds a character which isn't between quotes; NULL if there isn't any
static char *FindUnquoted(char *text, char wanted)
{
  bool isQuoted = false;
  for (; *text; text++)
  {
    if (*text == '"')
    {
      isQuoted = !isQuoted;
    }
    else if (*text == wanted && !isQuoted)
    {
      return text;
    }
  }
  return NULL;
}

static bool HasOpenQuote(const char *line)
{
  bool isOpen = false;
  for (; *line; line++)
  {
    isOpen = isOpen != (*line == '"');
  }
  return isOpen;
}

// Returns the next word and moves the position after it; NULL at the end. The line is
// modified: the words lose their quotes, and get a null terminator.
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
  char *end = c; // without the quotes it can only be shorter
  bool isQuoted = false;
  for (; *c && (isQuoted || !isspace(*c)); c++)
  {
    if (*c == '"')
    {
      isQuoted = !isQuoted;
    }
    else
    {
      *end++ = *c;
    }
  }
  *position = (*c != '\0') ? c + 1 : c;
  *end = '\0';
  return word;
}

// Understands "command arguments... [> file]" and ">> file"; see Run for pipes. Returns an error
// message, or NULL.
static const char *Parse(char *line, ParsedCommand *commandOut)
{
  char *word;
  char *output = FindUnquoted(line, '>');
  *commandOut = (ParsedCommand){0};

  if (output != NULL)
  {
    *output++ = '\0';
    commandOut->Append = (*output == '>');
    output += commandOut->Append;
    commandOut->OutputPath = GetWord(&output);
    if (commandOut->OutputPath == NULL)
    {
      return "missing output file";
    }
    if (GetWord(&output) != NULL)
    {
      return "nothing can follow the output file";
    }
  }

  while ((word = GetWord(&line)) != NULL)
  {
    if (commandOut->Argc == MAX_ARGS)
    {
      return "too many arguments";
    }
    commandOut->Argv[commandOut->Argc++] = word;
  }
  return (commandOut->Argc == 0 && commandOut->OutputPath != NULL) ? "missing command" : NULL;
}

// ---- Running ----

// Programs are files in /bin, or anywhere else if the name contains a slash
static bool FindProgram(const char *name, char pathOut[FS_MAX_PATH])
{
  FAT_File file;
  const char *directory = (strchr(name, '/') != NULL) ? FILES_GetCurrentDirectory() : PROGRAMS_DIRECTORY;

  return FS_ResolvePath(directory, name, pathOut) && FS_Open(pathOut, &file);
}

// Returns false if the user stopped it with Ctrl+C
static bool Execute(ParsedCommand *command, ProcessInput input)
{
  char path[FS_MAX_PATH];

  if (COMMANDS_Execute(command->Argc, command->Argv))
  {
    return true;
  }
  if (FindProgram(command->Argv[0], path))
  {
    return PROCESS_Run(path, command->Argc, command->Argv, input);
  }
  eprintf("%s: command not found. Type 'help' for a list of commands.\n", command->Argv[0]);
  return true;
}

// If the line ends with '&', removes it and returns true
static bool RemoveAmpersand(char *line)
{
  size_t length = strlen(line);
  while (length > 0 && isspace(line[length - 1]))
  {
    length--;
  }
  if (length == 0 || line[length - 1] != '&')
  {
    return false;
  }
  line[length - 1] = '\0';
  return true;
}

// Starts a program and doesn't wait for it: the shell can be used in the meantime
static void RunInBackground(char *line)
{
  ParsedCommand command;
  char path[FS_MAX_PATH];

  if (FindUnquoted(line, '|') != NULL || FindUnquoted(line, '>') != NULL)
  {
    eprintf("programs in the background can't use | or >\n");
    return;
  }

  const char *error = Parse(line, &command);
  if (error == NULL && command.Argc == 0)
  {
    error = "missing command";
  }
  if (error != NULL)
  {
    eprintf("%s\n", error);
  }
  else if (!FindProgram(command.Argv[0], path))
  {
    eprintf("%s: program not found. Commands can't run in the background.\n", command.Argv[0]);
  }
  else
  {
    int id = PROCESS_Start(path, command.Argc, command.Argv, FILES_GetCurrentDirectory());
    if (id != 0)
    {
      cprintf(COLOR_MUTED, "[%d] %s\n", id, command.Argv[0]);
    }
  }
}

// Runs commands separated by '|': the output of each one is the input of the next.
// The output of the last one can go to a file. The commands run one after the other,
// so everything has to fit in memory. Returns false if the user stopped it with Ctrl+C.
static bool Run(char *line)
{
  bool isStopped = false;
  ProcessInput input = {NULL, 0};
  char *inputBuffer = NULL;

  while (line != NULL)
  {
    ParsedCommand command;
    char *next = FindUnquoted(line, '|');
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
      isStopped = !Execute(&command, input);
      break;
    }

    char *output = kmalloc(MAX_CAPTURED_OUTPUT);
    if (output == NULL)
    {
      eprintf("Not enough memory\n");
      break;
    }

    StartCapture(output, MAX_CAPTURED_OUTPUT);
    isStopped = !Execute(&command, input);
    size_t length = StopCapture();

    kfree(inputBuffer);
    inputBuffer = output;
    input = (ProcessInput){output, length};

    if (isStopped)
    {
      break;
    }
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
  return !isStopped;
}

// Runs what is between the ';' of a line, one after the other, until Ctrl+C is pressed
static void RunLine(char *line)
{
  if (HasOpenQuote(line))
  {
    eprintf("missing \"\n");
    return;
  }

  while (line != NULL)
  {
    char *next = FindUnquoted(line, ';');
    if (next != NULL)
    {
      *next++ = '\0';
    }

    if (RemoveAmpersand(line))
    {
      RunInBackground(line);
    }
    else if (!Run(line))
    {
      break;
    }
    line = next;
  }
}

void SHELL_Run(void)
{
  char line[SHELL_MAX_LINE];

  for (;;)
  {
    FILES_CheckCurrentDirectory();
    LINE_Read(line, PrintPrompt);
    if (line[0] != '\0')
    {
      LINE_AddToHistory(line);
    }
    FILES_CheckCurrentDirectory(); // again, because the desktop works while the line is written
    RunLine(line);
  }
}
