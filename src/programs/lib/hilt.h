#pragma once

// The library of the programs: system calls and some helpers

#include <core/arrays.h>
#include <core/ctype.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/console/console.h> // only for the colors
#include <drivers/keyboard.h>        // only for the keys
#include <drivers/rtc.h>             // only for the type of the date
#include <drivers/speaker.h>         // only for the limits
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/syscall.h>

void __attribute__((noreturn)) Exit(int code);

void printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void SetColor(Color color);

// Formats to a string; it is cut if it doesn't fit
void snprintf(char *text, size_t size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

int ReadKey(void);    // waits until a key is pressed
int TryReadKey(void); // returns KEY_NONE if no key was pressed

void Sleep(uint32_t milliseconds);
uint32_t GetTime(void); // milliseconds since the system started
DateTime GetDate(void);

// Starts a tone in the speaker, and doesn't wait until it ends. False if the frequency (in
// Hz) or the duration are out of range: see <drivers/speaker.h>
bool PlayTone(uint32_t frequency, uint32_t milliseconds);

// Returns the size of the file, -1 if it doesn't exist, or -2 if it can't be read. If it is
// bigger than the buffer, only the beginning is read.
int ReadFile(const char *path, void *buffer, uint32_t size);
bool WriteFile(const char *path, const void *data, uint32_t size);

// The index starts at 0. False if there are no more entries.
bool ReadDirectory(const char *path, uint32_t index, DirectoryEntry *entryOut);

// Reads a whole file as text or, if the path is NULL, what another command sent
// through a pipe. Prints an error and exits if it isn't possible.
uint32_t ReadText(const char *path, char *buffer, uint32_t size);

// Reads a positive number, which is all of the text. False if it isn't one, or if it's too big.
bool ParseCount(const char *text, int *numberOut);

// Gives the next line and moves the position after it; NULL at the end. The text is
// modified: the line gets a null terminator.
char *NextLine(char **position);

// For the rest of the library: calls the kernel
int SystemCall(Syscall number, uint32_t a, uint32_t b, uint32_t c, uint32_t d);

// ---- Full screen programs, in the terminal. For windows, see window.h ----

void ClearScreen(void); // also moves the cursor to the top
void GetScreenSize(int *widthOut, int *heightOut);
void Draw(int x, int y, char c, Color color);
void DrawString(int x, int y, const char *text, Color color);

// ---- Random numbers ----

uint32_t Random(uint32_t limit); // less than the limit
