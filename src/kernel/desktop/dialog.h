#pragma once

#include "window.h"

// Asks before doing something that can't be undone. The texts are copied. Enter accepts;
// Escape, or clicking somewhere else, cancels.
void DIALOG_Confirm(const char *title, const char *text, const char *button, void (*onAccept)(void));

extern Window g_DialogWindow; // for windows.c
