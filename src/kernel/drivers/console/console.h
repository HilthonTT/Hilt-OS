#pragma once

#include <stdbool.h>
#include <stdint.h>

// Text console, drawn by one of the display drivers

typedef enum
{
  COLOR_BLACK,
  COLOR_BLUE,
  COLOR_GREEN,
  COLOR_CYAN,
  COLOR_RED,
  COLOR_MAGENTA,
  COLOR_BROWN,
  COLOR_LIGHT_GRAY,
  COLOR_DARK_GRAY,
  COLOR_LIGHT_BLUE,
  COLOR_LIGHT_GREEN,
  COLOR_LIGHT_CYAN,
  COLOR_LIGHT_RED,
  COLOR_LIGHT_MAGENTA,
  COLOR_YELLOW,
  COLOR_WHITE,
} Color;

#define CONSOLE_COLOR(foreground, background) ((foreground) | ((background) << 4))
#define CONSOLE_DEFAULT_COLOR CONSOLE_COLOR(COLOR_LIGHT_GRAY, COLOR_BLACK)

typedef struct
{
  const char *Name;
  int Width; // in characters
  int Height;
  void (*DrawCell)(int x, int y, char c, uint8_t color);

  // Drawing the cell again must erase the cursor, unless it is drawn by the hardware
  void (*DrawCursor)(int x, int y, uint8_t color);
  void (*HideCursor)(void);
} ConsoleDriver;

// Requires the heap. False if there is not enough memory.
bool CONSOLE_Initialize(const ConsoleDriver *driver);

const ConsoleDriver *CONSOLE_GetDriver(void);

void CONSOLE_Clear(void);
void CONSOLE_PutChar(char c);
void CONSOLE_SetColor(uint8_t color);
uint8_t CONSOLE_GetColor(void);
void CONSOLE_ShowCursor(bool visible);

// Changes a single character, without moving the cursor
void CONSOLE_SetCell(int x, int y, char c, uint8_t color);

// Draws everything again, after something else used the screen
void CONSOLE_Redraw(void);
