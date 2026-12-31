#pragma once

#include <stdbool.h>
#include <stdint.h>

// Text console, drawn by one of the display drivers

// The colors have names of what they are for; see theme.c. In text mode the
// background can only be one of the first 8.
typedef enum
{
  COLOR_BACKGROUND,
  COLOR_SURFACE, // background of bars
  COLOR_ERROR,
  COLOR_ACCENT_DARK,
  COLOR_MUTED, // less important text
  COLOR_ACCENT,
  COLOR_HIGHLIGHT,
  COLOR_TEXT,
  COLOR_STRONG, // more important text
  COLOR_COUNT,
} Color;

#define CONSOLE_COLOR(foreground, background) ((foreground) | ((background) << 4))
#define CONSOLE_DEFAULT_COLOR CONSOLE_COLOR(COLOR_TEXT, COLOR_BACKGROUND)

typedef struct
{
  const char *Name;
  int Width; // in characters
  int Height;
  int HeaderHeight; // lines at the top for the status bar: only SetCell changes them
  void (*DrawCell)(int x, int y, char c, uint8_t color);

  // Drawing the cell again must erase the cursor, unless it is drawn by the hardware
  void (*DrawCursor)(int x, int y);
  void (*HideCursor)(void);

  // Can be NULL. Called before the lines move up: the first one is going to disappear.
  void (*OnScroll)(void);
} ConsoleDriver;

// Requires the heap. False if there is not enough memory.
bool CONSOLE_Initialize(const ConsoleDriver *driver);

const ConsoleDriver *CONSOLE_GetDriver(void);
int CONSOLE_GetHeaderHeight(void);

// Uses another driver, which can't have more characters than the first one, and
// clears the screen
void CONSOLE_SetDriver(const ConsoleDriver *driver);

// Goes back to the first driver, to be sure that messages can be seen
void CONSOLE_RestoreDriver(void);

void CONSOLE_Clear(void);
void CONSOLE_PutChar(char c);
void CONSOLE_SetColor(uint8_t color);
uint8_t CONSOLE_GetColor(void);
void CONSOLE_ShowCursor(bool visible);

void CONSOLE_SetCursor(int x, int y);

// Changes a single character, without moving the cursor
void CONSOLE_SetCell(int x, int y, char c, uint8_t color);

// Fills part of a line with a text, followed by spaces
void CONSOLE_SetText(int x, int y, int width, const char *text, uint8_t color);

// Draws everything again, after something else used the screen
void CONSOLE_Redraw(void);
