#pragma once

#include "window.h"

// What the parts of the desktop need from each other. Applications only use window.h and
// desktop.h.

// ---- desktop.c ----

Rect DESKTOP_GetScreen(void);
void DESKTOP_Invalidate(Rect rect); // draws it again soon

// ---- windows.c ----

#define WORKSPACE_COUNT 4

typedef enum
{
  SNAP_LEFT,
  SNAP_RIGHT,
  SNAP_FULL,
} SnapPosition;

void WINDOWS_Initialize(void);
void WINDOWS_Draw(Rect dirty);

Window *WINDOWS_GetFocused(void); // or NULL
void WINDOWS_Minimize(Window *window);
void WINDOWS_Snap(Window *window, SnapPosition position);
void WINDOWS_Restore(Window *window); // to its size before snapping it
void WINDOWS_TileAll(void);           // next to each other, if their size can change

int WINDOWS_GetWorkspace(void);
void WINDOWS_SetWorkspace(int workspace);
void WINDOWS_MoveToWorkspace(Window *window, int workspace); // and goes there
bool WINDOWS_IsWorkspaceUsed(int workspace);

// From the front to the back, only those which are open. NULL after the last one.
Window *WINDOWS_GetOpen(int index);

void WINDOWS_Press(int x, int y, MouseButton button);
void WINDOWS_MoveMouse(int x, int y);
void WINDOWS_ReleaseMouse(void);

// Tells them about the focus and the time
void WINDOWS_UpdateFocus(void);
void WINDOWS_Tick(void);

// ---- taskbar.c ----

void TASKBAR_Draw(Rect dirty);
void TASKBAR_Invalidate(void);
void TASKBAR_Tick(void);
bool TASKBAR_Press(int x, int y); // false if it is somewhere else
void TASKBAR_MoveMouse(int x, int y);

// ---- overlay.c: over everything else ----

void OVERLAY_Draw(Rect dirty);
void OVERLAY_Tick(void);

// The list of windows of Alt+Tab
void SWITCHER_Next(void); // also opens it
void SWITCHER_Accept(void);
void SWITCHER_Cancel(void);
