#pragma once

#include "../window.h"
#include <drivers/console/console.h>

// The applications of the desktop which are part of the kernel. Each one is in its own
// file, and has one window. The others are programs: see ../program.h.

extern Window g_LauncherWindow;
extern Window g_TodayWindow;
extern Window g_PowerWindow;
extern Window g_TerminalWindow;
extern Window g_FilesWindow;
extern Window g_PicturesWindow;
extern Window g_PaintWindow;
extern Window g_MonitorWindow;
extern Window g_SettingsWindow;

// ---- Programs ----

#define NOTES_PATH "/bin/notes"
#define CALCULATOR_PATH "/bin/calcpad"
#define TETRIS_PATH "/bin/tetris"
#define MINES_PATH "/bin/mines"

// ---- Terminal ----

const ConsoleDriver *TERMINAL_GetConsoleDriver(void);
void TERMINAL_InvalidateChanges(void); // what the console wrote since the last time

// Shows the terminal and runs a command, if it isn't busy with something else
void TERMINAL_RunCommand(const char *command);

// ---- Files ----

void FILES_OpenDirectoryWindow(const char *path);

// Opens or runs anything, like when it is clicked in the window
void FILES_OpenPath(const char *path);

// ---- Pictures ----

void PICTURES_OpenFile(const char *path);
