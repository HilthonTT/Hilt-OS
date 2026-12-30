#pragma once

#include <stdbool.h>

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

  // Only for the desktop: the console never gets them
  KEY_PRINT_SCREEN,
  KEY_F2,
  KEY_SUPER,            // pressed and released, without any other key
  KEY_COMMAND_RELEASED, // Alt or Super, after using it with another key
} Key;

// Added to the keys which are pressed together with Alt or Super: these are the shortcuts
// of the desktop
#define KEY_COMMAND 0x1000

#define KEY_CTRL(letter) ((letter) - 'a' + 1)

void KEYBOARD_Initialize(void);

// Waits until a key is pressed. Calls onIdle (which can be NULL) again and again
// while waiting.
int KEYBOARD_ReadKey(void (*onIdle)(void));

// Was Ctrl+C pressed since the last call to KEYBOARD_Flush or KEYBOARD_ClearInterrupted?
bool KEYBOARD_IsInterrupted(void);

// Forgets the keys which weren't read yet, and the last Ctrl+C
void KEYBOARD_Flush(void);
void KEYBOARD_ClearInterrupted(void);

// Returns KEY_NONE if no key was pressed
int KEYBOARD_TryReadKey(void);

// ---- For the desktop ----

// Afterwards, the keys only arrive at the console if the desktop sends them
void KEYBOARD_SetDesktop(bool hasDesktop);
int KEYBOARD_TryReadDesktopKey(void);
void KEYBOARD_SendToConsole(int key);
