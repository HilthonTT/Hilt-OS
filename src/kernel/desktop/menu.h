#pragma once

#include "window.h"

// A list of actions, which opens with the right button of the mouse. It closes when
// something is chosen, with Escape, or when something else is clicked.

typedef struct
{
  int Id;
  const char *Label;
  const char *Shortcut; // only text; can be NULL
  bool IsFirstOfGroup;  // there is a line over it
  bool IsDisabled;
} MenuItem;

#define MENU_MAX_ITEMS 10

// The position is on the screen. The items are copied, but not their text.
void MENU_Open(int x, int y, const MenuItem *items, int count, void (*onSelect)(int id));

extern Window g_MenuWindow; // for windows.c
