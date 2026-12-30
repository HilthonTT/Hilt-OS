#pragma once

#include <stdbool.h>
#include <stdint.h>

// The part of the system calls that is about windows. Each program can have one window.
// Positions are relative to its content, which begins under the title. If there is a
// sidebar, it is at the left of the content: its positions are negative.

typedef struct
{
  const char *Title;
  uint16_t Width, Height; // of the content
  uint16_t SidebarWidth;  // 0 if there isn't any
  bool CanResize;
} WindowOptions;

// ---- Contents ----

// Programs don't draw on the screen: they describe everything that their window shows
// with a list of shapes, and the desktop draws them when it needs to.
typedef enum
{
  SHAPE_FILL,          // a rectangle, from one color at the top to another at the bottom
  SHAPE_OUTLINE,       // the border of a rectangle
  SHAPE_TEXT,          // starts at X, Y
  SHAPE_TEXT_LIMITED,  // the same, but it is cut if it is wider than Width
  SHAPE_TEXT_RIGHT,    // ends at X
  SHAPE_TEXT_CENTERED, // in the rectangle
  SHAPE_SYMBOL,        // at X, Y; see <desktop/icons.h>
  SHAPE_CLIP,          // the next shapes are only visible in this rectangle
} ShapeKind;

typedef struct
{
  uint8_t Kind;
  uint8_t Style;      // font or symbol
  uint8_t Corners[4]; // radius: top left, top right, bottom left, bottom right
  int16_t X, Y, Width, Height;
  uint32_t Color, BottomColor; // 0xAARRGGBB
  uint32_t Text;               // where it starts in the texts
} WindowShape;

typedef struct
{
  const WindowShape *Shapes;
  uint32_t ShapeCount;
  const char *Texts; // all of them, one after the other, each with its null terminator
  uint32_t TextsSize;
} WindowContents;

#define WINDOW_MAX_SHAPES 2048
#define WINDOW_MAX_TEXTS (32 * 1024)

// ---- Events ----

#define EVENT_MAX_PATH 256

typedef enum
{
  EVENT_RESIZE, // X and Y are the new size; it is also the first event
  EVENT_FOCUS,  // Value: does it get the keys now?
  EVENT_KEY,    // Value: see <drivers/keyboard.h>
  EVENT_CLICK,  // X and Y; Value is 1 for the right button
  EVENT_WHEEL,  // Value: positive when moving down
  EVENT_OPEN,   // Path: the user wants to open this file
  EVENT_CLOSE,  // the program should save its things and exit
  EVENT_STYLE,  // the user chose other colors: just draw everything again
} WindowEventKind;

typedef struct
{
  WindowEventKind Kind;
  int X, Y;
  int Value;
  char Path[EVENT_MAX_PATH];
} WindowEvent;

#define EVENT_WAIT_FOREVER 0xFFFFFFFF
