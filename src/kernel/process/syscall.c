#include <sys/syscall.h>
#include "process.h"
#include "syscall.h"
#include "thread.h"
#include <arch/i686/io.h>
#include <arch/i686/isr.h>
#include <arch/i686/paging.h>
#include <core/minmax.h>
#include <drivers/console/console.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <fs/filesystem.h>
#include <shell/files.h>
#include <shell/statusbar.h>
#include <stddef.h>
#include <stdio.h>

// The program can pass any number as a pointer, so all of them must be checked
// before using them. If they are wrong, it has a bug and we stop it.

static void *GetBuffer(const Registers *regs, uint32_t address, uint32_t size, bool writable)
{
  if (!i686_Paging_CheckUser(address, size, writable))
  {
    PROCESS_Crash("invalid pointer in a system call", regs->eip);
  }
  return (void *)address;
}

static const char *GetString(const Registers *regs, uint32_t address)
{
  uint32_t end = address;
  while (*(const char *)GetBuffer(regs, end, 1, false) != '\0')
  {
    end++;
  }
  return (const char *)address;
}

static bool GetPath(const Registers *regs, uint32_t address, char resolvedOut[FS_MAX_PATH])
{
  return FS_ResolvePath(FILES_GetCurrentDirectory(), GetString(regs, address), resolvedOut);
}

// Called again and again while waiting
static void Idle(void)
{
  STATUSBAR_Update();
  PROCESS_StopIfRequested();
}

static int Write(const Registers *regs)
{
  const char *text = GetBuffer(regs, regs->ebx, regs->ecx, false);
  for (uint32_t i = 0; i < regs->ecx; i++)
  {
    putc(text[i]);
  }
  return 0;
}

static int ReadInput(const Registers *regs)
{
  return PROCESS_ReadInput(GetBuffer(regs, regs->ebx, regs->ecx, true), regs->ecx);
}

static int ReadKey(const Registers *regs)
{
  // games don't wait for keys, and the cursor would be in the way
  CONSOLE_ShowCursor(regs->ebx != 0);
  return regs->ebx ? KEYBOARD_ReadKey(Idle) : KEYBOARD_TryReadKey();
}

static int Sleep(const Registers *regs)
{
  uint64_t end = PIT_GetMilliseconds() + regs->ebx;
  while (PIT_GetMilliseconds() < end)
  {
    Idle();
    THREAD_Wait();
  }
  return 0;
}

static int ReadFile(const Registers *regs)
{
  char path[FS_MAX_PATH];
  FAT_File file;
  void *buffer = GetBuffer(regs, regs->ecx, regs->edx, true);

  if (!GetPath(regs, regs->ebx, path) || !FS_Open(path, &file) || file.IsDirectory)
  {
    return -1;
  }

  uint32_t size = min(file.Size, regs->edx);
  return (FAT_Read(&file, size, buffer) == size) ? (int)file.Size : -1;
}

static int WriteFile(const Registers *regs)
{
  char path[FS_MAX_PATH];
  const void *data = GetBuffer(regs, regs->ecx, regs->edx, false);

  return (GetPath(regs, regs->ebx, path) && FS_WriteFile(path, data, regs->edx) == FAT_OK) ? 0 : -1;
}

static uint8_t GetColor(uint32_t color)
{
  return CONSOLE_COLOR((color < COLOR_COUNT) ? color : COLOR_TEXT, COLOR_BACKGROUND);
}

// Programs can't draw over the status bar: their first line is the one after it
static int Draw(const Registers *regs)
{
  const ConsoleDriver *console = CONSOLE_GetDriver();
  uint32_t height = console->Height - CONSOLE_GetHeaderHeight();

  if (regs->ebx >= (uint32_t)console->Width || regs->ecx >= height)
  {
    return -1;
  }
  CONSOLE_SetCell(regs->ebx, regs->ecx + CONSOLE_GetHeaderHeight(), regs->edx, GetColor(regs->esi));
  return 0;
}

static int Dispatch(const Registers *regs)
{
  switch (regs->eax)
  {
  case SYSCALL_EXIT:
    PROCESS_Exit(regs->ebx & 0xFF);
  case SYSCALL_WRITE:
    return Write(regs);
  case SYSCALL_READ_INPUT:
    return ReadInput(regs);
  case SYSCALL_READ_KEY:
    return ReadKey(regs);
  case SYSCALL_SLEEP:
    return Sleep(regs);
  case SYSCALL_GET_TIME:
    return PIT_GetMilliseconds();
  case SYSCALL_READ_FILE:
    return ReadFile(regs);
  case SYSCALL_WRITE_FILE:
    return WriteFile(regs);
  case SYSCALL_SET_COLOR:
    CONSOLE_SetColor(GetColor(regs->ebx));
    return 0;
  case SYSCALL_CLEAR:
    CONSOLE_Clear();
    return 0;
  case SYSCALL_DRAW:
    return Draw(regs);
  case SYSCALL_GET_SCREEN:
    return CONSOLE_GetDriver()->Width | ((CONSOLE_GetDriver()->Height - CONSOLE_GetHeaderHeight()) << 16);
  default:
    return -1;
  }
}

static void HandleInterrupt(Registers *regs)
{
  // the timer and the keyboard must continue to work
  i686_EnableInterrupts();
  regs->eax = Dispatch(regs);
  i686_DisableInterrupts();
}

void SYSCALL_Initialize(void)
{
  i686_ISR_RegisterHandler(SYSCALL_INTERRUPT, HandleInterrupt);
}
