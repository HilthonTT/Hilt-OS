#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Programs run in ring 3, one at a time. They can only use their own memory, and
// ask the kernel for everything else with system calls.

typedef struct
{
  const char *Data;
  size_t Size;
} ProcessInput;

// Runs a program until it finishes. The path must be absolute. The input is what
// it can read with SYSCALL_READ_INPUT. Prints an error if something goes wrong.
void PROCESS_Run(const char *path, int argc, char **argv, ProcessInput input);

// ---- For interrupt handlers, while a program is running ----

void __attribute__((noreturn)) PROCESS_Exit(int code);

// Stops it because of an exception
void __attribute__((noreturn)) PROCESS_Crash(const char *reason, uint32_t eip);

// Stops it if Ctrl+C was pressed
void PROCESS_StopIfRequested(void);

// Returns the number of bytes, 0 at the end
size_t PROCESS_ReadInput(char *buffer, size_t size);
