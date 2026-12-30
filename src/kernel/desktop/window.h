#pragma once

#include "graphics.h"
#include "style.h"
#include <stdbool.h>

// A window has a content panel and, optionally, a sidebar at its left
typedef struct Window
{
  const char *Title;
  const char *Heading; // over the content, if there is a sidebar
  Rect Frame;
  int SidebarWidth;
  bool CanMaximize;
  bool IsPopup; // without buttons, and it closes when another window is used

  // Everything below can be NULL. Positions are relative to the area that is drawn,
  // which doesn't include the top of the window.
  void (*Draw)(struct Window *window, Rect content);
  void (*DrawSidebar)(struct Window *window, Rect sidebar);
  void (*OnOpen)(struct Window *window);
  void (*OnClick)(struct Window *window, int x, int y);
  void (*OnSidebarClick)(struct Window *window, int x, int y);
  void (*OnWheel)(struct Window *window, int amount);
  void (*OnKey)(struct Window *window, int key);
  void (*OnResize)(struct Window *window);
  void (*OnFocus)(struct Window *window, bool isFocused);
  void (*OnTick)(struct Window *window);  // every second, while it is open
  bool (*OnClose)(struct Window *window); // false to stay open

  // used by desktop.c
  bool IsOpen, IsMinimized, IsMaximized;
  Rect NormalFrame; // when it isn't maximized
} Window;

// Adds a window to the desktop, still closed, and chooses its position. False if there
// are too many.
bool WINDOW_Add(Window *window);
void WINDOW_Remove(Window *window);

Rect WINDOW_GetContent(const Window *window);
Rect WINDOW_GetSidebar(const Window *window);

// Shows it in front of the others; this window gets the keys
void WINDOW_Open(Window *window);
void WINDOW_Close(Window *window);
bool WINDOW_IsFocused(const Window *window);

// Draws it again soon
void WINDOW_Invalidate(const Window *window);
void WINDOW_InvalidatePart(const Window *window, Rect part); // relative to the content
