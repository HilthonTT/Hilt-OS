#pragma once

#include "graphics.h"
#include "style.h"
#include <stdbool.h>

typedef enum
{
  MOUSE_LEFT,
  MOUSE_RIGHT,
} MouseButton;

typedef enum
{
  POPUP_NONE,   // a normal window
  POPUP_CENTER, // over the middle of the taskbar
  POPUP_CORNER, // over the clock
  POPUP_FREE,   // where its frame is
} PopupKind;

// A window has a content panel and, optionally, a sidebar at its left
typedef struct Window
{
  const char *Title;
  const char *Heading; // after the title, if there is a sidebar
  Rect Frame;
  int SidebarWidth;
  bool CanResize;
  PopupKind Popup; // without a title, and it closes when another window is used

  // Everything below can be NULL. Positions are relative to the area that is drawn,
  // which doesn't include the top of the window.
  void (*Draw)(struct Window *window, Rect content);
  void (*DrawSidebar)(struct Window *window, Rect sidebar);
  void (*OnOpen)(struct Window *window);
  void (*OnClick)(struct Window *window, int x, int y);
  void (*OnRightClick)(struct Window *window, int x, int y);
  void (*OnDrag)(struct Window *window, int x, int y); // after a click, until it is released
  void (*OnMouseMove)(struct Window *window, int x, int y); // without any button
  void (*OnSidebarClick)(struct Window *window, int x, int y);
  void (*OnWheel)(struct Window *window, int amount);
  void (*OnKey)(struct Window *window, int key);
  void (*OnResize)(struct Window *window);
  void (*OnFocus)(struct Window *window, bool isFocused);
  void (*OnTick)(struct Window *window);  // every second, while it is open
  bool (*OnClose)(struct Window *window); // false to stay open

  // used by windows.c
  bool IsOpen, IsMinimized, IsSnapped;
  int Workspace;
  Rect NormalFrame; // when it isn't snapped
} Window;

// Adds a window to the desktop, still closed, and chooses its position. False if there
// are too many.
bool WINDOW_Add(Window *window);
void WINDOW_Remove(Window *window);

Rect WINDOW_GetContent(const Window *window);
Rect WINDOW_GetSidebar(const Window *window);

// Shows it in front of the others; this window gets the keys. If it's in another
// workspace, goes there.
void WINDOW_Open(Window *window);
void WINDOW_Close(Window *window);
bool WINDOW_IsFocused(const Window *window);

// Draws it again soon
void WINDOW_Invalidate(const Window *window);
void WINDOW_InvalidatePart(const Window *window, Rect part); // relative to the content
