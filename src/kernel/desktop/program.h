#pragma once

#include "window.h"
#include <process/process.h>
#include <sys/window.h>

// Windows which belong to programs

// NULL if there is no desktop, or not enough memory. The window is visible immediately.
struct ProgramWindow *PROGRAM_CreateWindow(const char *path, const WindowOptions *options);
void PROGRAM_DestroyWindow(struct ProgramWindow *program);

// Shown over the content, next to a sidebar
void PROGRAM_SetHeading(struct ProgramWindow *program, const char *heading);

// Replaces what the window shows. The contents are copied, so they can be in the memory
// of the program. False if something in them is wrong, or if there isn't enough memory.
bool PROGRAM_Show(struct ProgramWindow *program, const WindowContents *contents);

// Returns false if nothing happened
bool PROGRAM_TryReadEvent(struct ProgramWindow *program, WindowEvent *eventOut);

// ---- For the desktop ----

// The window of a program, or NULL. The path must be absolute.
Window *PROGRAM_FindWindow(const char *path);

// Starts a program which has a window, or shows its window if it's already running. The
// file to open can be NULL.
void PROGRAM_Launch(const char *path, const char *file);

// Is the user waiting for the window of a program?
bool PROGRAM_IsStarting(void);

// After changing g_Style
void PROGRAM_NotifyStyle(void);

// Asks all the windows to close, so the programs save their things, and waits for them
void PROGRAM_CloseAll(void);
