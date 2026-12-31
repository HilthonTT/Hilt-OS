#include "commands.h"
#include "calculator.h"
#include "files.h"
#include "shell.h"
#include <apps/editor.h>
#include <apps/gradient.h>
#include <apps/snake.h>
#include <arch/i686/cpu.h>
#include <core/arrays.h>
#include <core/string.h>
#include <desktop/desktop.h>
#include <drivers/console/console.h>
#include <drivers/pci.h>
#include <drivers/pit.h>
#include <drivers/rtc.h>
#include <hal/hal.h>
#include <mm/heap.h>
#include <mm/memory_map.h>
#include <process/process.h>
#include <limits.h>
#include <log.h>
#include <stdio.h>
#include <version.h>

#define HELP_COLUMNS 6

typedef struct
{
  const char *Name; // NULL for the title of a group, which is in the description
  const char *Arguments;
  const char *Description;
  int MinArguments;
  void (*Execute)(int argc, char **argv);
} Command;

static void PrintLabel(const char *label)
{
  cprintf(COLOR_MUTED, "  %-10s", label);
}

static void edit(int argc, char **argv)
{
  (void)argc;
  char path[FS_MAX_PATH];
  if (FILES_Resolve(argv[1], path))
  {
    EDITOR_Run(path);
  }
}

static void run(int argc, char **argv)
{
  (void)argc;
  SHELL_RunScript(argv[1]);
}

static void open(int argc, char **argv)
{
  (void)argc;
  char path[FS_MAX_PATH];
  if (!DESKTOP_IsRunning())
  {
    eprintf("This command needs the desktop.\n");
  }
  else if (FILES_Resolve(argv[1], path))
  {
    DESKTOP_OpenPath(path);
  }
}

static void echo(int argc, char **argv)
{
  for (int i = 1; i < argc; i++)
  {
    printf("%s%s", argv[i], (i < argc - 1) ? " " : "");
  }
  putc('\n');
}

static void notify(int argc, char **argv)
{
  char text[SHELL_MAX_LINE] = "";
  for (int i = 1, length = 0; i < argc; i++) // it always fits, because it comes from a line
  {
    strcpy(&text[length], argv[i]);
    length += strlen(argv[i]);
    strcpy(&text[length++], (i < argc - 1) ? " " : "");
  }

  if (DESKTOP_IsRunning())
  {
    DESKTOP_Notify("Terminal", text);
  }
  else
  {
    eprintf("This command needs the desktop.\n");
  }
}

static void screenshot(int argc, char **argv)
{
  (void)argc, (void)argv;
  if (DESKTOP_IsRunning())
  {
    DESKTOP_TakeScreenshot();
  }
  else
  {
    eprintf("This command needs the desktop.\n");
  }
}

static void calc(int argc, char **argv)
{
  char expression[SHELL_MAX_LINE] = "";
  size_t length = 0;

  for (int i = 1; i < argc; i++) // it always fits, because it comes from a line
  {
    strcpy(&expression[length], argv[i]);
    length += strlen(argv[i]);
    strcpy(&expression[length++], " ");
  }

  long long result;
  const char *error = CALCULATOR_Evaluate(expression, &result);
  if (error != NULL)
  {
    eprintf("calc: %s\n", error);
    return;
  }

  printf("%lld", result);
  cprintf(COLOR_MUTED, "  0x%llx\n", (unsigned long long)result);
}

static void ps(int argc, char **argv)
{
  (void)argc, (void)argv;
  cprintf(COLOR_MUTED, "   Id  Program       Memory    Processor time\n");
  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    const Process *process = PROCESS_Get(i);
    if (process != NULL)
    {
      printf("%5d  %-12s %4lu KB  %8lu.%03lu s\n", process->Id, PROCESS_GetName(process),
             process->MemorySize / 1024, process->ProcessorTime / 1000, process->ProcessorTime % 1000);
    }
  }
}

static void kill(int argc, char **argv)
{
  for (int i = 1; i < argc; i++)
  {
    long long id;
    Process *process = NULL;
    if (CALCULATOR_Evaluate(argv[i], &id) == NULL && id > 0 && id <= INT_MAX)
    {
      process = PROCESS_Find(id);
    }

    if (process != NULL)
    {
      process->MustStop = true;
    }
    else
    {
      eprintf("%s: there is no program with this id, see 'ps'\n", argv[i]);
    }
  }
}

static void history(int argc, char **argv)
{
  (void)argc, (void)argv;
  SHELL_PrintHistory();
}

static void clear(int argc, char **argv)
{
  (void)argc, (void)argv;
  CONSOLE_Clear();
}

static void date(int argc, char **argv)
{
  (void)argc, (void)argv;
  DateTime now = RTC_GetDateTime();
  printf("%04u-%02u-%02u %02u:%02u:%02u\n",
         now.Year, now.Month, now.Day, now.Hour, now.Minute, now.Second);
}

static void uptime(int argc, char **argv)
{
  (void)argc, (void)argv;
  unsigned long long milliseconds = PIT_GetMilliseconds();
  unsigned long long seconds = milliseconds / 1000;
  printf("%llu:%02llu:%02llu.%03llu\n",
         seconds / 3600, seconds / 60 % 60, seconds % 60, milliseconds % 1000);
}

static void meminfo(int argc, char **argv)
{
  (void)argc, (void)argv;
  HeapStats heap = HEAP_GetStats();

  cprintf(COLOR_ACCENT, "Physical memory\n");
  MEMORY_PrintMap();
  cprintf(COLOR_ACCENT, "\nSummary\n");
  PrintLabel("Usable");
  printf("%llu KB\n", MEMORY_GetUsableSize() / 1024);
  PrintLabel("Heap");
  printf("%lu KB, %lu KB used\n", heap.Total / 1024, (heap.Used + 1023) / 1024);
}

static void sysinfo(int argc, char **argv)
{
  (void)argc, (void)argv;
  const ConsoleDriver *console = CONSOLE_GetDriver();
  const FAT_Volume *volume = FS_GetVolume();
  char processor[CPU_NAME_SIZE];

  PrintLabel("System");
  printf(OS_NAME " " OS_VERSION "\n");

  CPU_GetName(processor);
  PrintLabel("Processor");
  printf("%s\n", processor);
  PrintLabel("Memory");
  printf("%llu KB\n", MEMORY_GetUsableSize() / 1024);
  PrintLabel("Display");
  printf("%s, %dx%d characters\n", console->Name, console->Width, console->Height);
  PrintLabel("Files");
  printf("FAT%d, %lu KB, %s\n", volume->Type, volume->TotalSectors / (1024 / FAT_SECTOR_SIZE),
         FS_IsPersistent() ? "on the hard disk" : "in memory");
}

static void dmesg(int argc, char **argv)
{
  (void)argc, (void)argv;
  LOG_Print();
}

static void lspci(int argc, char **argv)
{
  (void)argc, (void)argv;
  const PCI_Device *device;

  for (int i = 0; (device = PCI_GetDevice(i)) != NULL; i++)
  {
    const char *vendor = PCI_GetVendorName(device);
    cprintf(COLOR_MUTED, "  %02x:%02x.%x  %04x:%04x  ", device->Bus, device->Device, device->Function,
            device->VendorId, device->DeviceId);
    printf("%-26s", PCI_GetTypeName(device));
    cprintf(COLOR_MUTED, "%s\n", vendor ? vendor : "");
  }
  if (PCI_GetDevice(0) == NULL)
  {
    eprintf("There is no PCI bus in this computer.\n");
  }
}

static void gradient(int argc, char **argv)
{
  (void)argc, (void)argv;
  if (!GRADIENT_Run())
  {
    eprintf("This command needs a graphics mode.\n");
  }
}

static void snake(int argc, char **argv)
{
  (void)argc, (void)argv;
  unsigned score = SNAKE_Run();
  printf("Game over! Your score: %u\n", score);
}

static void crash(int argc, char **argv)
{
  (void)argc, (void)argv;
  // written in assembly, because dividing by 0 is undefined behavior in C
  __asm__ volatile("divl %2" : : "a"(1), "d"(0), "r"(0) : "cc");
}

static void reboot(int argc, char **argv)
{
  (void)argc, (void)argv;
  DESKTOP_PrepareShutdown();
  HAL_Reboot();
}

static void shutdown(int argc, char **argv)
{
  (void)argc, (void)argv;
  DESKTOP_PrepareShutdown();
  HAL_PowerOff();
  printf("This machine can't be powered off by software. You can turn it off now.\n");
}

static void help(int argc, char **argv);

static const Command g_Commands[] = {
    {NULL, NULL, "Files", 0, NULL},
    {"ls", "[directory]", "List files", 0, FILES_ls},
    {"tree", "[directory]", "List files, including subdirectories", 0, FILES_tree},
    {"cd", "[directory]", "Change the current directory", 0, FILES_cd},
    {"pwd", "", "Show the current directory", 0, FILES_pwd},
    {"cat", "<file>...", "Show the contents of files", 1, FILES_cat},
    {"hexdump", "<file>", "Show a file in hexadecimal", 1, FILES_hexdump},
    {"edit", "<file>", "Edit a text file", 1, edit},
    {"open", "<path>", "Open a file or directory in a window", 1, open},
    {"touch", "<file>...", "Create empty files", 1, FILES_touch},
    {"mkdir", "<directory>...", "Create directories", 1, FILES_mkdir},
    {"cp", "[-r] <from> <to>", "Copy a file or, with -r, a directory", 2, FILES_cp},
    {"mv", "<from> <to>", "Move or rename a file or directory", 2, FILES_mv},
    {"rm", "[-r] <path>...", "Delete files and empty directories; with -r, also what is in them", 1, FILES_rm},
    {"df", "", "Show how much space is free", 0, FILES_df},

    {NULL, NULL, "Tools", 0, NULL},
    {"echo", "[text]...", "Print some text", 0, echo},
    {"notify", "<text>...", "Show a notification on the desktop", 1, notify},
    {"screenshot", "", "Save an image of the screen in /shots", 0, screenshot},
    {"calc", "<expression>", "Calculate, for example: calc (1 + 2) * 0x10", 1, calc},
    {"date", "", "Show the date and time", 0, date},
    {"run", "<file>", "Run the commands of a text file; " SHELL_STARTUP_SCRIPT " runs when the system starts", 1, run},
    {"history", "", "Show the last commands", 0, history},
    {"clear", "", "Clear the screen", 0, clear},
    {"help", "[command]", "Explain the commands", 0, help},

    {NULL, NULL, "System", 0, NULL},
    {"sysinfo", "", "Show information about the system", 0, sysinfo},
    {"meminfo", "", "Show the memory map and heap usage", 0, meminfo},
    {"lspci", "", "Show the devices of the computer", 0, lspci},
    {"dmesg", "", "Show the messages of the kernel", 0, dmesg},
    {"uptime", "", "Show how long the system has been running", 0, uptime},
    {"ps", "", "Show the programs which are running", 0, ps},
    {"kill", "<id>...", "Stop programs", 1, kill},
    {"crash", "", "Divide by zero, to see a kernel panic", 0, crash},
    {"reboot", "", "Restart the computer", 0, reboot},
    {"shutdown", "", "Turn off the computer", 0, shutdown},

    {NULL, NULL, "Fun", 0, NULL},
    {"snake", "", "Play a game", 0, snake},
    {"gradient", "", "Graphics demo", 0, gradient},
};

// Prints names next to each other, in lines which aren't too long
static void PrintName(const char *name, int *column)
{
  if (*column == HELP_COLUMNS)
  {
    printf("\n%-11s", "");
    *column = 0;
  }
  printf("%-11s", name);
  (*column)++;
}

static void PrintPrograms(void)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;
  int column = 0;

  cprintf(COLOR_ACCENT, "\n  %-9s", "Programs");
  if (!FS_Open(PROGRAMS_DIRECTORY, &directory))
  {
    return;
  }
  while (FAT_ReadEntry(&directory, &entry))
  {
    if (!(entry.Attributes & FAT_ATTRIBUTE_DIRECTORY))
    {
      char name[FAT_NAME_SIZE];
      FAT_GetEntryName(&entry, name);
      PrintName(name, &column);
    }
  }
}

static void PrintCommandHelp(const Command *command)
{
  cprintf(COLOR_STRONG, "%s ", command->Name);
  cprintf(COLOR_MUTED, "%s\n", command->Arguments);
  printf("  %s\n", command->Description);
}

static void help(int argc, char **argv)
{
  int column = 0;

  for (size_t i = 0; i < SIZE(g_Commands); i++)
  {
    const Command *command = &g_Commands[i];
    if (argc > 1)
    {
      if (command->Name != NULL && strcmp(command->Name, argv[1]) == 0)
      {
        PrintCommandHelp(command);
        return;
      }
    }
    else if (command->Name == NULL)
    {
      cprintf(COLOR_ACCENT, "%s  %-9s", (i > 0) ? "\n" : "", command->Description);
      column = 0;
    }
    else
    {
      PrintName(command->Name, &column);
    }
  }

  if (argc > 1)
  {
    eprintf("%s: there is no help about this\n", argv[1]);
    return;
  }

  PrintPrograms();
  cprintf(COLOR_MUTED, "\n\n  help <command>          more about a command\n"
                       "  command > file          save the output; >> adds it to the end\n"
                       "  command; command        run one after the other\n"
                       "  \"some words\"            only one argument, with its spaces and symbols\n"
                       "  command | program       send the output to a program\n"
                       "  Tab                     complete names\n"
                       "  Ctrl+C                  stop a program\n");
}

const char *COMMANDS_GetName(int index)
{
  for (size_t i = 0; i < SIZE(g_Commands); i++)
  {
    if (g_Commands[i].Name != NULL && index-- == 0)
    {
      return g_Commands[i].Name;
    }
  }
  return NULL;
}

bool COMMANDS_Execute(int argc, char **argv)
{
  for (size_t i = 0; i < SIZE(g_Commands); i++)
  {
    const Command *command = &g_Commands[i];
    if (command->Name == NULL || strcmp(argv[0], command->Name) != 0)
    {
      continue;
    }

    if (argc - 1 < command->MinArguments)
    {
      eprintf("Usage: %s %s\n", command->Name, command->Arguments);
    }
    else
    {
      command->Execute(argc, argv);
    }
    return true;
  }

  return false;
}
