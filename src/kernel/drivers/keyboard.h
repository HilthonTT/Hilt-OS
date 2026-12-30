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
} Key;

#define KEY_CTRL(letter) ((letter) - 'a' + 1)

void KEYBOARD_Initialize(void);
int KEYBOARD_ReadKey(void);    // waits until a key is pressed
int KEYBOARD_TryReadKey(void); // returns KEY_NONE if no key was pressed
