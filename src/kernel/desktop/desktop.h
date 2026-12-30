#pragma once

#include <stdbool.h>

// Starts the graphical desktop in its own thread, with the console in a window. False
// if there is no graphics mode or not enough memory: the console stays on the screen.
bool DESKTOP_Start(void);
bool DESKTOP_IsRunning(void);

// Something else wants to use the whole screen, or stops using it
void DESKTOP_SetPaused(bool paused);

// These are remembered for the next time. The wallpaper is the path of an image, or
// WALLPAPER_WAVES. The theme is an index of g_Themes.
void DESKTOP_SetWallpaper(const char *path);
const char *DESKTOP_GetWallpaper(void);
void DESKTOP_SetTheme(int theme);
int DESKTOP_GetTheme(void);

// Shows a message in a corner for some seconds. Does nothing without a desktop.
void DESKTOP_Notify(const char *title, const char *text);

// Saves an image of the screen, soon
void DESKTOP_TakeScreenshot(void);

// Opens a file or directory with the application for it. The path must be absolute.
void DESKTOP_OpenPath(const char *path);

// Saves what isn't saved yet, before turning off
void DESKTOP_PrepareShutdown(void);
