#pragma once

#include <stdint.h>

// Small drawings with lines of only one color
typedef enum
{
  SYMBOL_HOME,
  SYMBOL_FOLDER,
  SYMBOL_PROGRAM,
  SYMBOL_DOCUMENT,
  SYMBOL_PICTURE,
  SYMBOL_BRUSH,
  SYMBOL_COMPUTER,
  SYMBOL_DISK,
  SYMBOL_PLUS,
  SYMBOL_CLOSE,
  SYMBOL_MAXIMIZE,
  SYMBOL_RESTORE,
  SYMBOL_MINIMIZE,
  SYMBOL_LEFT,
  SYMBOL_RIGHT,
  SYMBOL_BACKSPACE,
  SYMBOL_ACTIVITY,
  SYMBOL_SEARCH,
  SYMBOL_POWER,
  SYMBOL_KEYBOARD,
  SYMBOL_CAMERA,
  SYMBOL_TILES,
  SYMBOL_FLAG,
  SYMBOL_MINE,
  SYMBOL_PENCIL,
  SYMBOL_CALCULATOR,
  SYMBOL_SLIDERS,
  SYMBOL_BLOCKS,
  SYMBOL_SNAKE,
  SYMBOL_GLIDER,
  SYMBOL_CODE,
  SYMBOL_QUESTION,
  SYMBOL_WAVES,
  SYMBOL_LOGO,
  SYMBOL_THEME,
  SYMBOL_CALENDAR,
  SYMBOL_COUNT,
} SymbolId;

#define SYMBOL_SIZE 16

void SYMBOL_Draw(SymbolId symbol, int x, int y, uint32_t color);
void SYMBOL_DrawScaled(SymbolId symbol, int x, int y, int size, uint32_t color);

// Applications have a symbol on a tile, which can have any size
typedef enum
{
  ICON_LAUNCHER,
  ICON_TERMINAL,
  ICON_FILES,
  ICON_NOTES,
  ICON_PICTURES,
  ICON_PAINT,
  ICON_MONITOR,
  ICON_CALCULATOR,
  ICON_SETTINGS,
  ICON_TETRIS,
  ICON_MINES,
  ICON_SNAKE,
  ICON_LIFE,
  ICON_BASIC,
  ICON_GUESS,
  ICON_GRADIENT,
  ICON_APP_COUNT,

  // for files, always with ICON_SIZE
  ICON_FOLDER = ICON_APP_COUNT,
  ICON_DOCUMENT,
  ICON_PICTURE,
  ICON_PROGRAM,
} IconId;

#define ICON_SIZE 48

void ICON_Draw(IconId icon, int x, int y);
void ICON_DrawScaled(IconId icon, int x, int y, int size);
