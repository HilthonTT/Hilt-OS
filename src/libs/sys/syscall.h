#pragma once

// The contract between the kernel and the programs.
//
// System calls use interrupt 0x80: the number is in eax, the arguments are in
// ebx, ecx, edx and esi, and the result is returned in eax.

#define SYSCALL_INTERRUPT 0x80

// Where programs are in memory. Each one can use up to 4 MB, including its stack.
#define USER_BASE 0x40000000
#define USER_END 0x40400000
#define USER_STACK_SIZE 0x10000

typedef enum
{
  SYSCALL_EXIT,         // (code); doesn't return
  SYSCALL_WRITE,        // (text, size)
  SYSCALL_READ_INPUT,   // (buffer, size): output of the previous command of a pipe
  SYSCALL_READ_KEY,     // (wait): 0 if there is none; see <drivers/keyboard.h>
  SYSCALL_SLEEP,        // (milliseconds)
  SYSCALL_GET_TIME,     // (): milliseconds since the system started
  SYSCALL_READ_FILE,    // (path, buffer, size): the size of the file, or -1. It is
                        // only read completely if it fits.
  SYSCALL_WRITE_FILE,   // (path, data, size): 0, or -1
  SYSCALL_SET_COLOR,    // (color)
  SYSCALL_CLEAR,        // ()
  SYSCALL_DRAW,         // (x, y, character, color)
  SYSCALL_GET_SCREEN,   // (): width | height << 16, in characters
  SYSCALL_COUNT,
} Syscall;
