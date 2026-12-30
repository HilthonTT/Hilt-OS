#include "commands.h"
#include <apps/gradient.h>
#include <apps/snake.h>
#include <core/arrays.h>
#include <core/ctype.h>
#include <core/string.h>
#include <cpuid.h>
#include <drivers/console/console.h>
#include <drivers/pit.h>
#include <drivers/rtc.h>
#include <fs/filesystem.h>
#include <hal/hal.h>
#include <mm/heap.h>
#include <mm/memory_map.h>
#include <stdio.h>

#define HIGHLIGHT CONSOLE_COLOR(COLOR_LIGHT_CYAN, COLOR_BLACK)

typedef struct
{
  const char *Name;
  const char *Arguments;
  const char *Description;
  int MinArguments;
  void (*Execute)(int argc, char **argv);
} Command;

static char g_CurrentDirectory[FS_MAX_PATH] = "/";

const char *COMMANDS_GetCurrentDirectory(void)
{
  return g_CurrentDirectory;
}

// Opens a path relative to the current directory; prints an error if it fails
static bool OpenPath(const char *path, FAT_File *fileOut)
{
  char resolved[FS_MAX_PATH];

  if (!FS_ResolvePath(g_CurrentDirectory, path, resolved) || !FS_Open(resolved, fileOut))
  {
    printf("%s: no such file or directory\n", path);
    return false;
  }
  return true;
}

static bool OpenRegularFile(const char *path, FAT_File *fileOut)
{
  if (!OpenPath(path, fileOut))
  {
    return false;
  }
  if (fileOut->IsDirectory)
  {
    printf("%s: is a directory\n", path);
    return false;
  }
  return true;
}

static void ls(int argc, char **argv)
{
  const char *path = (argc > 1) ? argv[1] : ".";
  FAT_File directory;
  FAT_DirectoryEntry entry;

  if (!OpenPath(path, &directory))
  {
    return;
  }
  if (!directory.IsDirectory)
  {
    printf("%s: not a directory\n", path);
    return;
  }

  while (FAT_ReadEntry(&directory, &entry))
  {
    char name[FAT_NAME_SIZE];
    FAT_GetEntryName(&entry, name);

    if (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY)
    {
      printf("     <DIR>  ");
      cprintf(CONSOLE_COLOR(COLOR_LIGHT_BLUE, COLOR_BLACK), "%s\n", name);
    }
    else
    {
      printf("%10u  %s\n", (unsigned)entry.Size, name);
    }
  }
}

static void cd(int argc, char **argv)
{
  const char *path = (argc > 1) ? argv[1] : "/";
  char resolved[FS_MAX_PATH];
  FAT_File directory;

  if (!OpenPath(path, &directory))
  {
    return;
  }
  if (!directory.IsDirectory)
  {
    printf("%s: not a directory\n", path);
    return;
  }

  FS_ResolvePath(g_CurrentDirectory, path, resolved); // OpenPath already checked it
  for (char *c = resolved; *c; c++)
  {
    *c = tolower(*c);
  }
  strcpy(g_CurrentDirectory, resolved);
}

static void pwd(int argc, char **argv)
{
  (void)argc, (void)argv;
  printf("%s\n", g_CurrentDirectory);
}

static void cat(int argc, char **argv)
{
  for (int i = 1; i < argc; i++)
  {
    FAT_File file;
    char buffer[FAT_SECTOR_SIZE];
    uint32_t read;

    if (!OpenRegularFile(argv[i], &file))
    {
      continue;
    }

    while ((read = FAT_Read(&file, sizeof(buffer), buffer)) > 0)
    {
      for (uint32_t j = 0; j < read; j++)
      {
        putc(buffer[j]);
      }
    }
  }
}

static void hexdump(int argc, char **argv)
{
  (void)argc;
  FAT_File file;
  uint8_t line[16];
  uint32_t offset = 0;
  uint32_t read;

  if (!OpenRegularFile(argv[1], &file))
  {
    return;
  }

  while ((read = FAT_Read(&file, sizeof(line), line)) > 0)
  {
    printf("%08x ", (unsigned)offset);

    for (uint32_t i = 0; i < sizeof(line); i++)
    {
      if (i < read)
      {
        printf(" %02x", line[i]);
      }
      else
      {
        printf("   ");
      }
    }

    printf("  ");
    for (uint32_t i = 0; i < read; i++)
    {
      putc(isprint(line[i]) ? line[i] : '.');
    }
    putc('\n');
    offset += read;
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
  printf("up %llu:%02llu:%02llu.%03llu\n",
         seconds / 3600, seconds / 60 % 60, seconds % 60, milliseconds % 1000);
}

static void meminfo(int argc, char **argv)
{
  (void)argc, (void)argv;
  HeapStats heap = HEAP_GetStats();

  printf("Physical memory map:\n");
  MEMORY_PrintMap();
  printf("Usable: %llu KB\n", MEMORY_GetUsableSize() / 1024);
  printf("Heap:   %lu KB, %lu KB used\n", heap.Total / 1024, (heap.Used + 1023) / 1024);
}

static void sysinfo(int argc, char **argv)
{
  (void)argc, (void)argv;
  const ConsoleDriver *console = CONSOLE_GetDriver();
  const FAT_Volume *volume = FS_GetVolume();
  unsigned eax, ebx, ecx, edx;

  if (__get_cpuid(0, &eax, &ebx, &ecx, &edx))
  {
    unsigned vendor[] = {ebx, edx, ecx, 0};
    printf("CPU:     %s", (const char *)vendor);

    // the name of the processor is returned by 3 functions, 16 bytes each
    unsigned name[13] = {0};
    if (__get_cpuid(0x80000004, &name[8], &name[9], &name[10], &name[11]))
    {
      __get_cpuid(0x80000002, &name[0], &name[1], &name[2], &name[3]);
      __get_cpuid(0x80000003, &name[4], &name[5], &name[6], &name[7]);
      printf(" - %s", (const char *)name);
    }
    putc('\n');
  }

  printf("Memory:  %llu KB\n", MEMORY_GetUsableSize() / 1024);
  printf("Console: %s, %dx%d characters\n", console->Name, console->Width, console->Height);
  printf("Ramdisk: FAT%d, %u KB\n", volume->Type, (unsigned)(volume->TotalSectors * FAT_SECTOR_SIZE / 1024));
}

static void gradient(int argc, char **argv)
{
  (void)argc, (void)argv;
  if (!GRADIENT_Run())
  {
    printf("This command needs a graphics mode.\n");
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
  HAL_Reboot();
}

static void shutdown(int argc, char **argv)
{
  (void)argc, (void)argv;
  HAL_PowerOff();
  printf("This machine can't be powered off by software. You can turn it off now.\n");
}

static void help(int argc, char **argv);

static const Command g_Commands[] = {
    {"help", "", "Show this list", 0, help},
    {"ls", "[path]", "List the files in a directory", 0, ls},
    {"cd", "[path]", "Change the current directory", 0, cd},
    {"pwd", "", "Show the current directory", 0, pwd},
    {"cat", "<file>...", "Show the contents of files", 1, cat},
    {"hexdump", "<file>", "Show the contents of a file in hexadecimal", 1, hexdump},
    {"echo", "[text]...", "Print some text", 0, echo},
    {"clear", "", "Clear the screen", 0, clear},
    {"date", "", "Show the date and time", 0, date},
    {"uptime", "", "Show how long the system has been running", 0, uptime},
    {"meminfo", "", "Show the memory map and heap usage", 0, meminfo},
    {"sysinfo", "", "Show information about the system", 0, sysinfo},
    {"snake", "", "Play a game", 0, snake},
    {"gradient", "", "Graphics demo", 0, gradient},
    {"crash", "", "Divide by zero, to see a kernel panic", 0, crash},
    {"reboot", "", "Restart the computer", 0, reboot},
    {"shutdown", "", "Turn off the computer", 0, shutdown},
};

static void help(int argc, char **argv)
{
  (void)argc, (void)argv;
  for (size_t i = 0; i < SIZE(g_Commands); i++)
  {
    const Command *command = &g_Commands[i];
    cprintf(HIGHLIGHT, "  %-9s", command->Name);
    printf("%-11s%s\n", command->Arguments, command->Description);
  }
}

bool COMMANDS_Execute(int argc, char **argv)
{
  for (size_t i = 0; i < SIZE(g_Commands); i++)
  {
    const Command *command = &g_Commands[i];
    if (strcmp(argv[0], command->Name) != 0)
    {
      continue;
    }

    if (argc - 1 < command->MinArguments)
    {
      printf("Usage: %s %s\n", command->Name, command->Arguments);
    }
    else
    {
      command->Execute(argc, argv);
    }
    return true;
  }

  return false;
}
