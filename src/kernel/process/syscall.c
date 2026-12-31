#include <sys/syscall.h>
#include "process.h"
#include "syscall.h"
#include "thread.h"
#include <arch/i686/io.h>
#include <arch/i686/isr.h>
#include <arch/i686/paging.h>
#include <core/minmax.h>
#include <core/string.h>
#include <desktop/program.h>
#include <desktop/style.h>
#include <drivers/console/console.h>
#include <drivers/keyboard.h>
#include <drivers/pit.h>
#include <drivers/rtc.h>
#include <drivers/speaker.h>
#include <fs/filesystem.h>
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
  return FS_ResolvePath(THREAD_GetProcess()->Directory, GetString(regs, address), resolvedOut);
}

// Called again and again while waiting
static void Idle(void)
{
  STATUSBAR_Update();
  PROCESS_StopIfRequested();
}

static bool IsForeground(void)
{
  return PROCESS_IsForeground(THREAD_GetProcess());
}

static int Write(const Registers *regs)
{
  PROCESS_Write(GetBuffer(regs, regs->ebx, regs->ecx, false), regs->ecx);
  return 0;
}

static int ReadInput(const Registers *regs)
{
  return PROCESS_ReadInput(GetBuffer(regs, regs->ebx, regs->ecx, true), regs->ecx);
}

static int ReadKey(const Registers *regs)
{
  while (!IsForeground())
  {
    if (!regs->ebx)
    {
      return KEY_NONE;
    }
    Idle(); // the keys are for others, so it waits until it is stopped
    THREAD_Wait();
  }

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

  if (!GetPath(regs, regs->ebx, path) || !FS_Open(path, &file))
  {
    return -1;
  }

  uint32_t size = min(file.Size, regs->edx);
  return (!file.IsDirectory && FAT_Read(&file, size, buffer) == size) ? (int)file.Size : -2;
}

static int WriteFile(const Registers *regs)
{
  char path[FS_MAX_PATH];
  const void *data = GetBuffer(regs, regs->ecx, regs->edx, false);

  return (GetPath(regs, regs->ebx, path) && FS_WriteFile(path, data, regs->edx) == FAT_OK) ? 0 : -1;
}

static int ReadDirectory(const Registers *regs)
{
  char path[FS_MAX_PATH];
  FAT_File directory;
  FAT_DirectoryEntry entry;
  DirectoryEntry *result = GetBuffer(regs, regs->edx, sizeof(DirectoryEntry), true);

  if (!GetPath(regs, regs->ebx, path) || !FS_Open(path, &directory) || !directory.IsDirectory)
  {
    return -1;
  }
  for (uint32_t i = 0; i <= regs->ecx; i++)
  {
    if (!FAT_ReadEntry(&directory, &entry))
    {
      return 0;
    }
  }

  _Static_assert(sizeof(result->Name) == FAT_NAME_SIZE, "the names must fit");
  FAT_GetEntryName(&entry, result->Name);
  result->IsDirectory = (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) != 0;
  result->Size = entry.Size;
  return 1;
}

static uint8_t GetColor(uint32_t color)
{
  return CONSOLE_COLOR((color < COLOR_COUNT) ? color : COLOR_TEXT, COLOR_BACKGROUND);
}

// Only the program in the foreground can use the whole screen
static int Clear(void)
{
  if (!IsForeground())
  {
    return -1;
  }
  CONSOLE_Clear();
  return 0;
}

// Programs can't draw over the status bar: their first line is the one after it
static int Draw(const Registers *regs)
{
  const ConsoleDriver *console = CONSOLE_GetDriver();
  uint32_t height = console->Height - CONSOLE_GetHeaderHeight();

  if (!IsForeground() || regs->ebx >= (uint32_t)console->Width || regs->ecx >= height)
  {
    return -1;
  }
  CONSOLE_SetCell(regs->ebx, regs->ecx + CONSOLE_GetHeaderHeight(), regs->edx, GetColor(regs->esi));
  return 0;
}

// ---- Windows ----

static int CreateWindow(const Registers *regs)
{
  Process *process = THREAD_GetProcess();
  WindowOptions options = *(const WindowOptions *)GetBuffer(regs, regs->ebx, sizeof(WindowOptions), false);
  options.Title = GetString(regs, (uint32_t)options.Title);

  if (process->Window == NULL)
  {
    process->Window = PROGRAM_CreateWindow(process->Path, &options);
    return (process->Window != NULL) ? 0 : -1;
  }
  return -1; // it already has one
}

static int SetHeading(const Registers *regs)
{
  struct ProgramWindow *window = THREAD_GetProcess()->Window;
  const char *heading = GetString(regs, regs->ebx);
  if (window == NULL)
  {
    return -1;
  }
  PROGRAM_SetHeading(window, heading);
  return 0;
}

static int ShowWindow(const Registers *regs)
{
  struct ProgramWindow *window = THREAD_GetProcess()->Window;
  WindowContents contents = *(const WindowContents *)GetBuffer(regs, regs->ebx, sizeof(WindowContents), false);

  if (window == NULL || contents.ShapeCount > WINDOW_MAX_SHAPES)
  {
    return -1;
  }
  contents.Shapes = GetBuffer(regs, (uint32_t)contents.Shapes, contents.ShapeCount * sizeof(WindowShape), false);
  contents.Texts = GetBuffer(regs, (uint32_t)contents.Texts, contents.TextsSize, false);
  return PROGRAM_Show(window, &contents) ? 0 : -1;
}

static int ReadEvent(const Registers *regs)
{
  struct ProgramWindow *window = THREAD_GetProcess()->Window;
  WindowEvent *event = GetBuffer(regs, regs->ebx, sizeof(WindowEvent), true);
  uint64_t begin = PIT_GetMilliseconds();

  if (window == NULL)
  {
    return -1;
  }
  while (!PROGRAM_TryReadEvent(window, event))
  {
    if (regs->ecx != EVENT_WAIT_FOREVER && PIT_GetMilliseconds() - begin >= regs->ecx)
    {
      return 0;
    }
    Idle();
    THREAD_Wait();
  }
  return 1;
}

static int MeasureText(const Registers *regs)
{
  const char *text = GetString(regs, regs->ecx);
  uint32_t width = 0;

  if (regs->ebx >= FONT_COUNT)
  {
    return -1;
  }
  for (; *text; text++)
  {
    width += FONT_GetGlyph(regs->ebx, *text)->Advance;
  }
  return min(width, 0xFFFFFFu) | (FONT_GetLineHeight(regs->ebx) << 24);
}

static int GetStyle(const Registers *regs)
{
  *(Style *)GetBuffer(regs, regs->ebx, sizeof(Style), true) = g_Style;
  return 0;
}

static int GetDate(const Registers *regs)
{
  *(DateTime *)GetBuffer(regs, regs->ebx, sizeof(DateTime), true) = RTC_GetDateTime();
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
    THREAD_GetProcess()->Color = GetColor(regs->ebx);
    return 0;
  case SYSCALL_CLEAR:
    return Clear();
  case SYSCALL_DRAW:
    return Draw(regs);
  case SYSCALL_GET_SCREEN:
    return CONSOLE_GetDriver()->Width | ((CONSOLE_GetDriver()->Height - CONSOLE_GetHeaderHeight()) << 16);
  case SYSCALL_READ_DIRECTORY:
    return ReadDirectory(regs);
  case SYSCALL_CREATE_WINDOW:
    return CreateWindow(regs);
  case SYSCALL_SET_HEADING:
    return SetHeading(regs);
  case SYSCALL_SHOW_WINDOW:
    return ShowWindow(regs);
  case SYSCALL_READ_EVENT:
    return ReadEvent(regs);
  case SYSCALL_MEASURE_TEXT:
    return MeasureText(regs);
  case SYSCALL_GET_STYLE:
    return GetStyle(regs);
  case SYSCALL_GET_DATE:
    return GetDate(regs);
  case SYSCALL_PLAY_TONE:
    return SPEAKER_Play(regs->ebx, regs->ecx) ? 0 : -1;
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
