#pragma once

// The library of the programs: system calls and some helpers

#include <core/arrays.h>
#include <core/ctype.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/console/console.h> // only for the colors
#include <drivers/keyboard.h>        // only for the keys
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void __attribute__((noreturn)) Exit(int code);

void printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
void SetColor(Color color);

int ReadKey(void);    // waits until a key is pressed
int TryReadKey(void); // returns KEY_NONE if no key was pressed

void Sleep(uint32_t milliseconds);
uint32_t GetTime(void); // milliseconds since the system started

// Returns the size of the file, or -1 if it doesn't exist. If it is bigger than the
// buffer, only the beginning is read.
int ReadFile(const char *path, void *buffer, uint32_t size);
bool WriteFile(const char *path, const void *data, uint32_t size);

// Reads a whole file as text or, if the path is NULL, what another command sent
// through a pipe. Prints an error and exits if it isn't possible.
uint32_t ReadText(const char *path, char *buffer, uint32_t size);

// Gives the next line and moves the position after it; NULL at the end. The text is
// modified: the line gets a null terminator.
char *NextLine(char **position);

// ---- Full screen programs ----

void ClearScreen(void); // also moves the cursor to the top
void GetScreenSize(int *widthOut, int *heightOut);
void Draw(int x, int y, char c, Color color);
void DrawString(int x, int y, const char *text, Color color);

// ---- Random numbers ----

uint32_t Random(uint32_t limit); // less than the limit
