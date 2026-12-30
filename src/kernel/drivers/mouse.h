#pragma once

#include <stdbool.h>

// PS/2 mouse. It shares its controller with the keyboard, which must be initialized first.

typedef struct
{
  int DeltaX, DeltaY; // to the right and down
  int Wheel;          // positive is down
  bool LeftButton, RightButton;
} MouseEvent;

// Returns false if there is no mouse
bool MOUSE_Initialize(void);

// Returns the next event, false if there isn't any
bool MOUSE_TryRead(MouseEvent *eventOut);
