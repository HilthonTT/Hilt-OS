#pragma once

// PS/2 keyboard, US layout

// Printable keys are represented by their ASCII codes, including '\n', '\b' and
// '\t'. Ctrl + letter gives the control characters 1 - 26.
typedef enum
{
  KEY_NONE = 0,
  KEY_ESCAPE = 27,

  KEY_UP = 0x100,
  KEY_DOWN,
  KEY_LEFT,
  KEY_RIGHT,
  KEY_HOME,
  KEY_END,
  KEY_DELETE,
  KEY_PAGE_UP,
  KEY_PAGE_DOWN,
} Key;

#define KEY_CTRL(letter) ((letter) - 'a' + 1)

void KEYBOARD_Initialize(void);

// Waits until a key is pressed. Calls onIdle (which can be NULL) again and again
// while waiting.
int KEYBOARD_ReadKey(void (*onIdle)(void));

// Returns KEY_NONE if no key was pressed
int KEYBOARD_TryReadKey(void);
