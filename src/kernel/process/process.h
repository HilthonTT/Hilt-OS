#pragma once

#include <fs/filesystem.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Programs run in ring 3, several at the same time. They can only use their own memory,
// and ask the kernel for everything else with system calls.

#define PROCESS_MAX_COUNT 16

typedef struct
{
  const char *Data;
  size_t Size;
} ProcessInput;

typedef struct Process
{
  int Id; // 0 if there is no process here
  char Path[FS_MAX_PATH];
  char Directory[FS_MAX_PATH]; // its paths are relative to this one
  ProcessInput Input;
  uint8_t Color;   // of its text
  bool MustStop;   // as soon as it leaves the kernel
  bool HasPrinted; // while it was in the background
  struct ProgramWindow *Window; // NULL if it doesn't have one

  void *Memory;
  uint32_t MemorySize;
  uint32_t *Pages; // its page table
  uint32_t EntryPoint, StackPointer;
  uint32_t ProcessorTime; // milliseconds
} Process;

// Runs a program in the foreground: it uses the console, and gets its keys. Returns when
// it finishes or, if nothing needs its output, when it opens a window. The path must be
// absolute. The input is what it can read with SYSCALL_READ_INPUT. Prints an error if
// something goes wrong. Returns false if the user stopped it with Ctrl+C.
bool PROCESS_Run(const char *path, int argc, char **argv, ProcessInput input);

// Starts a program in the background, and returns immediately: its id, or 0 after
// printing an error
int PROCESS_Start(const char *path, int argc, char **argv, const char *directory);

// The index goes from 0 to PROCESS_MAX_COUNT - 1. NULL if there is no process there.
Process *PROCESS_Get(int index);
Process *PROCESS_Find(int id);
const char *PROCESS_GetName(const Process *process);
bool PROCESS_IsForeground(const Process *process);

// ---- For interrupt handlers, while a program is running ----

void __attribute__((noreturn)) PROCESS_Exit(int code);

// Stops it because of an exception
void __attribute__((noreturn)) PROCESS_Crash(const char *reason, uint32_t eip);

// Stops it if Ctrl+C was pressed, or if somebody else wants it to stop
void PROCESS_StopIfRequested(void);

// Prints text of the current program
void PROCESS_Write(const char *text, size_t size);

// Returns the number of bytes, 0 at the end
size_t PROCESS_ReadInput(char *buffer, size_t size);
