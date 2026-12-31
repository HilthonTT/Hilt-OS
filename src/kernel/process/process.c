#include "process.h"
#include "elf.h"
#include "thread.h"
#include <arch/i686/paging.h>
#include <arch/i686/usermode.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <desktop/desktop.h>
#include <desktop/program.h>
#include <drivers/keyboard.h>
#include <mm/heap.h>
#include <shell/files.h>
#include <shell/line_editor.h>
#include <stdio.h>
#include <sys/syscall.h>

#define STACK_BEGIN (USER_END - USER_STACK_SIZE)

// Programs have to end before this, so there is a gap which can't be used between
// them and the stack: if it grows too much, they crash
#define IMAGE_END (STACK_BEGIN - 0x10000)

#define KERNEL_STACK_SIZE (16 * 1024) // used by its system calls

static Process g_Processes[PROCESS_MAX_COUNT];
static int g_LastId = 0;
static int g_Foreground = 0; // id of the program that uses the console, or 0

static uint32_t RoundUpToPage(uint32_t size)
{
  return (size + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
}

// Programs can also be started by the desktop, while a line is being written in the shell
static void PrintError(const char *name, const char *error)
{
  LINE_Interrupt();
  eprintf("%s: %s\n", name, error);
  LINE_Resume();
}

static void *LoadFile(const char *path, uint32_t *sizeOut)
{
  FAT_File file;
  if (!FS_Open(path, &file) || file.IsDirectory || file.Size == 0)
  {
    PrintError(path, "not a program");
    return NULL;
  }

  void *data = kmalloc(file.Size);
  if (data == NULL)
  {
    PrintError(path, "not enough memory");
    return NULL;
  }
  if (FAT_Read(&file, file.Size, data) != file.Size)
  {
    PrintError(path, "read error");
    kfree(data);
    return NULL;
  }

  *sizeOut = file.Size;
  return data;
}

// Copies the arguments to the stack; the memory is where the kernel sees its first
// byte. Returns the initial stack pointer: argc and argv are there.
static uint32_t PushArguments(uint8_t *memory, int argc, char **argv)
{
  // the command line is short, so all of this always fits
  uint32_t offset = USER_STACK_SIZE;
  uint32_t pointersSize = (argc + 1) * sizeof(uint32_t);

  for (int i = 0; i < argc; i++)
  {
    offset -= strlen(argv[i]) + 1;
  }
  uint32_t stringOffset = offset;

  offset = (offset - pointersSize) & ~15u;
  uint32_t *pointers = (uint32_t *)&memory[offset];
  uint32_t pointersAddress = STACK_BEGIN + offset;

  for (int i = 0; i < argc; i++)
  {
    pointers[i] = STACK_BEGIN + stringOffset;
    strcpy((char *)&memory[stringOffset], argv[i]);
    stringOffset += strlen(argv[i]) + 1;
  }
  pointers[argc] = 0;

  offset -= 16;
  uint32_t *arguments = (uint32_t *)&memory[offset];
  arguments[0] = argc;
  arguments[1] = pointersAddress;
  return STACK_BEGIN + offset;
}

static void MapSegments(uint32_t *pages, const ELF_Program *program, const uint8_t *file, uint8_t *memory)
{
  for (uint32_t i = 0; i < program->SegmentCount; i++)
  {
    const ELF_Segment *segment = &program->Segments[i];
    uint32_t offset = segment->Address - USER_BASE;

    memcpy(&memory[offset], &file[segment->FileOffset], segment->FileSize);

    for (uint32_t page = 0; page < segment->MemorySize; page += PAGE_SIZE)
    {
      i686_Paging_MapUser(pages, segment->Address + page, (uint32_t)&memory[offset + page], segment->Writable);
    }
  }
}

// Gives the process its memory, with the program in it: its page table, the program and
// the stack. Prints an error if it isn't possible.
static bool Load(Process *process, int argc, char **argv)
{
  uint32_t fileSize;
  ELF_Program program;

  uint8_t *file = LoadFile(process->Path, &fileSize);
  if (file == NULL)
  {
    return false;
  }
  if (!ELF_Parse(file, fileSize, USER_BASE, IMAGE_END, &program))
  {
    PrintError(process->Path, "not a program");
    kfree(file);
    return false;
  }

  uint32_t imageSize = RoundUpToPage(program.End - USER_BASE);
  uint32_t size = PAGE_SIZE + imageSize + USER_STACK_SIZE;
  process->Memory = kmalloc(size + PAGE_SIZE); // it has to be aligned
  if (process->Memory == NULL)
  {
    PrintError(process->Path, "not enough memory");
    kfree(file);
    return false;
  }

  uint8_t *memory = (uint8_t *)RoundUpToPage((uint32_t)process->Memory);
  uint8_t *image = memory + PAGE_SIZE;
  uint8_t *stack = image + imageSize;
  memset(memory, 0, size);
  process->MemorySize = size;
  process->Pages = (uint32_t *)memory;

  MapSegments(process->Pages, &program, file, image);
  kfree(file);
  for (uint32_t offset = 0; offset < USER_STACK_SIZE; offset += PAGE_SIZE)
  {
    i686_Paging_MapUser(process->Pages, STACK_BEGIN + offset, (uint32_t)&stack[offset], true);
  }

  process->EntryPoint = program.Entry;
  process->StackPointer = PushArguments(stack, argc, argv);
  return true;
}

// Every program begins here, in its own thread
static void EnterProgram(void)
{
  const Process *process = THREAD_GetProcess();
  i686_EnterUserMode(process->EntryPoint, process->StackPointer);
}

static Process *Create(const char *path, int argc, char **argv, const char *directory, ProcessInput input)
{
  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    Process *process = &g_Processes[i];
    if (process->Id != 0)
    {
      continue;
    }

    *process = (Process){.Input = input, .Color = CONSOLE_DEFAULT_COLOR};
    strcpy(process->Path, path);
    strcpy(process->Directory, directory);
    if (!Load(process, argc, argv))
    {
      return NULL;
    }
    if (!THREAD_Create(EnterProgram, KERNEL_STACK_SIZE, process))
    {
      PrintError(path, "not enough memory");
      kfree(process->Memory);
      return NULL;
    }
    process->Id = ++g_LastId;
    return process;
  }

  LINE_Interrupt();
  eprintf("Too many programs are running\n");
  LINE_Resume();
  return NULL;
}

int PROCESS_Start(const char *path, int argc, char **argv, const char *directory)
{
  Process *process = Create(path, argc, argv, directory, (ProcessInput){NULL, 0});
  return (process != NULL) ? process->Id : 0;
}

bool PROCESS_Run(const char *path, int argc, char **argv, ProcessInput input)
{
  KEYBOARD_ClearInterrupted(); // it was for something else
  Process *process = Create(path, argc, argv, FILES_GetCurrentDirectory(), input);
  if (process == NULL)
  {
    return true;
  }

  int id = process->Id;
  bool isInPipe = IsCapturing() || input.Data != NULL;
  g_Foreground = id;
  while (PROCESS_Find(id) != NULL && (isInPipe || process->Window == NULL))
  {
    THREAD_Wait();
  }
  g_Foreground = 0;

  CONSOLE_ShowCursor(true);
  bool isStopped = KEYBOARD_IsInterrupted();
  if (isStopped)
  {
    KEYBOARD_Flush(); // the shell shouldn't see that Ctrl+C
  }
  return !isStopped;
}

Process *PROCESS_Get(int index)
{
  return (g_Processes[index].Id != 0) ? &g_Processes[index] : NULL;
}

Process *PROCESS_Find(int id)
{
  for (int i = 0; i < PROCESS_MAX_COUNT; i++)
  {
    if (id != 0 && g_Processes[i].Id == id)
    {
      return &g_Processes[i];
    }
  }
  return NULL;
}

const char *PROCESS_GetName(const Process *process)
{
  return strrchr(process->Path, '/') + 1; // the path is absolute
}

bool PROCESS_IsForeground(const Process *process)
{
  return process->Id == g_Foreground;
}

// ---- While it is running ----

// A program in the background shares the console with the shell: its text starts in a new
// line, and at the end, the shell shows again what was being written
static void BeginOutput(Process *process)
{
  if (!PROCESS_IsForeground(process) && !process->HasPrinted)
  {
    process->HasPrinted = true;
    LINE_Interrupt();
  }
}

void PROCESS_Exit(int code)
{
  Process *process = THREAD_GetProcess();

  if (code > 0)
  {
    BeginOutput(process);
    eprintf("%s: failed with code %d\n", PROCESS_GetName(process), code);
  }
  if (process->Window != NULL)
  {
    PROGRAM_DestroyWindow(process->Window);
  }
  if (process->HasPrinted)
  {
    LINE_Resume();
  }

  i686_Paging_SetUserPages(NULL); // they are in the memory which is freed
  kfree(process->Memory);
  process->Id = 0;
  THREAD_Exit();
}

// Without a message: there was another one
static void __attribute__((noreturn)) Stop(void)
{
  PROCESS_Exit(0);
}

void PROCESS_Crash(const char *reason, uint32_t eip)
{
  Process *process = THREAD_GetProcess();
  dprintf("%s crashed: %s at %08lx.\n", PROCESS_GetName(process), reason, eip);
  BeginOutput(process);
  eprintf("\n%s crashed: %s at %08lx\n", PROCESS_GetName(process), reason, eip);

  char title[48];
  snprintf(title, sizeof(title), "%s crashed", PROCESS_GetName(process));
  DESKTOP_Notify(title, reason);
  Stop();
}

void PROCESS_StopIfRequested(void)
{
  const Process *process = THREAD_GetProcess();
  if (process->MustStop)
  {
    Stop();
  }
  if (PROCESS_IsForeground(process) && KEYBOARD_IsInterrupted())
  {
    eprintf("^C\n");
    Stop();
  }
}

void PROCESS_Write(const char *text, size_t size)
{
  Process *process = THREAD_GetProcess();
  uint8_t oldColor = CONSOLE_GetColor();

  BeginOutput(process);
  CONSOLE_SetColor(process->Color);
  for (size_t i = 0; i < size; i++)
  {
    if (PROCESS_IsForeground(process))
    {
      putc(text[i]);
    }
    else
    {
      putcUncaptured(text[i]); // it isn't what is being captured
    }
  }
  CONSOLE_SetColor(oldColor);
}

size_t PROCESS_ReadInput(char *buffer, size_t size)
{
  ProcessInput *input = &THREAD_GetProcess()->Input;
  size = min(size, input->Size);
  memcpy(buffer, input->Data, size);
  input->Data += size;
  input->Size -= size;
  return size;
}
