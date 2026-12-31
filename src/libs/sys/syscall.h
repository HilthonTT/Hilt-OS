#pragma once

// The contract between the kernel and the programs.
//
// System calls use interrupt 0x80: the number is in eax, the arguments are in
// ebx, ecx, edx and esi, and the result is returned in eax.

#include <stdbool.h>
#include <stdint.h>

#define SYSCALL_INTERRUPT 0x80

// Where programs are in memory. Each one can use up to 4 MB, including its stack.
#define USER_BASE 0x40000000
#define USER_END 0x40400000
#define USER_STACK_SIZE 0x10000

typedef struct
{
  char Name[13];
  bool IsDirectory;
  uint32_t Size;
} DirectoryEntry;

typedef enum
{
  SYSCALL_EXIT,         // (code); doesn't return
  SYSCALL_WRITE,        // (text, size)
  SYSCALL_READ_INPUT,   // (buffer, size): output of the previous command of a pipe
  SYSCALL_READ_KEY,     // (wait): 0 if there is none; see <drivers/keyboard.h>
  SYSCALL_SLEEP,        // (milliseconds)
  SYSCALL_GET_TIME,     // (): milliseconds since the system started
  SYSCALL_READ_FILE,    // (path, buffer, size): the size of the file, -1 if it doesn't
                        // exist, or -2 if it can't be read. It is only read
                        // completely if it fits.
  SYSCALL_WRITE_FILE,   // (path, data, size): 0, or -1
  SYSCALL_SET_COLOR,    // (color)
  SYSCALL_CLEAR,        // ()
  SYSCALL_DRAW,         // (x, y, character, color)
  SYSCALL_GET_SCREEN,   // (): width | height << 16, in characters
  SYSCALL_READ_DIRECTORY, // (path, index, entry): 1, 0 if there are less entries, or -1

  // see <sys/window.h>
  SYSCALL_CREATE_WINDOW, // (options): 0, or -1 if it isn't possible
  SYSCALL_SET_HEADING,   // (text): shown over the content, next to a sidebar
  SYSCALL_SHOW_WINDOW,   // (contents): 0, or -1
  SYSCALL_READ_EVENT,    // (event, milliseconds to wait): 1, or 0 if nothing happened
  SYSCALL_MEASURE_TEXT,  // (font, text): width in 1/64 of a pixel | height << 24
  SYSCALL_GET_STYLE,     // (style): see <desktop/style.h>

  SYSCALL_GET_DATE,      // (date): see <drivers/rtc.h>
  SYSCALL_PLAY_TONE,     // (frequency, milliseconds): 0, or -1; see <drivers/speaker.h>
  SYSCALL_COUNT,
} Syscall;
