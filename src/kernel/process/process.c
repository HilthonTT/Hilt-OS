#include "process.h"
#include "elf.h"
#include <arch/i686/paging.h>
#include <arch/i686/usermode.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/keyboard.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <stdio.h>
#include <sys/syscall.h>

#define STACK_BEGIN (USER_END - USER_STACK_SIZE)

// Programs have to end before this, so there is a gap which can't be used between
// them and the stack: if it grows too much, they crash
#define IMAGE_END (STACK_BEGIN - 0x10000)

static ProcessInput g_Input;

static uint32_t RoundUpToPage(uint32_t size)
{
  return (size + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
}

static void *LoadFile(const char *path, uint32_t *sizeOut)
{
  FAT_File file;
  if (!FS_Open(path, &file) || file.IsDirectory || file.Size == 0)
  {
    eprintf("%s: not a program\n", path);
    return NULL;
  }

  void *data = kmalloc(file.Size);
  if (data == NULL)
  {
    eprintf("Not enough memory\n");
    return NULL;
  }
  if (FAT_Read(&file, file.Size, data) != file.Size)
  {
    eprintf("%s: read error\n", path);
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

static void MapSegments(const ELF_Program *program, const uint8_t *file, uint8_t *memory)
{
  for (uint32_t i = 0; i < program->SegmentCount; i++)
  {
    const ELF_Segment *segment = &program->Segments[i];
    uint32_t offset = segment->Address - USER_BASE;

    memcpy(&memory[offset], &file[segment->FileOffset], segment->FileSize);

    for (uint32_t page = 0; page < segment->MemorySize; page += PAGE_SIZE)
    {
      i686_Paging_MapUser(segment->Address + page, (uint32_t)&memory[offset + page], segment->Writable);
    }
  }
}

void PROCESS_Run(const char *path, int argc, char **argv, ProcessInput input)
{
  uint32_t fileSize;
  ELF_Program program;

  uint8_t *file = LoadFile(path, &fileSize);
  if (file == NULL)
  {
    return;
  }
  if (!ELF_Parse(file, fileSize, USER_BASE, IMAGE_END, &program))
  {
    eprintf("%s: not a program\n", path);
    kfree(file);
    return;
  }

  // the program, followed by its stack
  uint32_t imageSize = RoundUpToPage(program.End - USER_BASE);
  uint32_t memorySize = imageSize + USER_STACK_SIZE;
  void *allocation = kmalloc(memorySize + PAGE_SIZE); // it has to be aligned
  if (allocation == NULL)
  {
    eprintf("Not enough memory\n");
    kfree(file);
    return;
  }

  uint8_t *memory = (uint8_t *)RoundUpToPage((uint32_t)allocation);
  uint8_t *stack = memory + imageSize;
  memset(memory, 0, memorySize);

  MapSegments(&program, file, memory);
  kfree(file);
  for (uint32_t offset = 0; offset < USER_STACK_SIZE; offset += PAGE_SIZE)
  {
    i686_Paging_MapUser(STACK_BEGIN + offset, (uint32_t)&stack[offset], true);
  }

  g_Input = input;
  KEYBOARD_ClearInterrupted(); // it was for something else
  int code = i686_EnterUserMode(program.Entry, PushArguments(stack, argc, argv));

  i686_Paging_UnmapAllUser();
  kfree(allocation);
  CONSOLE_SetColor(CONSOLE_DEFAULT_COLOR);
  CONSOLE_ShowCursor(true);
  if (KEYBOARD_IsInterrupted())
  {
    KEYBOARD_Flush(); // the shell shouldn't see that Ctrl+C
  }
  if (code > 0)
  {
    eprintf("%s: failed with code %d\n", argv[0], code);
  }
}

void PROCESS_Exit(int code)
{
  // negative codes are ours: we already printed what happened
  i686_LeaveUserMode(max(code, -1));
}

void PROCESS_Crash(const char *reason, uint32_t eip)
{
  eprintf("\nThe program crashed: %s at %08lx\n", reason, eip);
  PROCESS_Exit(-1);
}

void PROCESS_StopIfRequested(void)
{
  if (KEYBOARD_IsInterrupted())
  {
    eprintf("^C\n");
    PROCESS_Exit(-1);
  }
}

size_t PROCESS_ReadInput(char *buffer, size_t size)
{
  size = min(size, g_Input.Size);
  memcpy(buffer, g_Input.Data, size);
  g_Input.Data += size;
  g_Input.Size -= size;
  return size;
}
