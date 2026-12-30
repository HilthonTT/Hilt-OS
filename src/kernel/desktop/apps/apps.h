#pragma once

#include "../window.h"
#include <drivers/console/console.h>

// The applications of the desktop. Each one is in its own file, and has one window.

extern Window g_LauncherWindow;
extern Window g_TerminalWindow;
extern Window g_FilesWindow;
extern Window g_NotesWindow;
extern Window g_PicturesWindow;
extern Window g_CalculatorWindow;
extern Window g_SettingsWindow;
extern Window g_PowerWindow;

// ---- Terminal ----

const ConsoleDriver *TERMINAL_GetConsoleDriver(void);
void TERMINAL_InvalidateChanges(void); // what the console wrote since the last time

// Shows the terminal and runs a command, if it isn't busy with something else
void TERMINAL_RunCommand(const char *command);
void TERMINAL_StartTetris(void);

// ---- Files ----

void FILES_OpenDirectoryWindow(const char *path);

// ---- Notes ----

bool NOTES_Initialize(void);
void NOTES_OpenFile(const char *path);
bool NOTES_Save(void); // only if it was modified; false if it fails

// ---- Pictures ----

void PICTURES_OpenFile(const char *path);
