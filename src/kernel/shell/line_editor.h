#pragma once

#include "shell.h"
#include <stdbool.h>

// Reads a line from the keyboard, with history and completion of names.
// printPrompt is called again after printing something in the middle of a line.
void LINE_Read(char lineOut[SHELL_MAX_LINE], void (*printPrompt)(void));

// Is it waiting for a new command, with nothing written yet?
bool LINE_IsWaiting(void);

// Is it waiting for a key, even if something is written already?
bool LINE_IsReading(void);

// Something else prints while a line is being written: begins a new line. Resume shows the
// line again.
void LINE_Interrupt(void);
void LINE_Resume(void);

void LINE_AddToHistory(const char *line);
void LINE_PrintHistory(void);
