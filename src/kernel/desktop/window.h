#pragma once

#include "graphics.h"
#include <stdbool.h>

// ---- Colors ----

#define UI_GLASS_TOP 0xB4303138 // over the blurred background
#define UI_GLASS_BOTTOM 0xD6121317
#define UI_OUTLINE 0x24FFFFFF
#define UI_CARD 0x12FFFFFF
#define UI_CARD_ACTIVE 0x30FFFFFF
#define UI_FIELD 0x70000000
#define UI_STRONG 0xFFFFFFFF
#define UI_TEXT 0xFFDCDCE0
#define UI_MUTED 0xFF9A9BA3
#define UI_DARK 0xFF17181B // on something bright
#define UI_ACCENT 0xFFFF7A33
#define UI_ACCENT_DARK 0xFFF2551F
#define UI_ERROR 0xFFFF6B6B

// ---- Windows ----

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
  void (*OnOpen)(void);
  void (*OnClick)(int x, int y);
  void (*OnSidebarClick)(int x, int y);
  void (*OnWheel)(int amount);
  void (*OnKey)(int key);
  void (*OnResize)(void);
  void (*OnTick)(void);    // every second, while it is open
  bool (*OnClose)(void);   // false to stay open

  // used by desktop.c
  bool IsOpen, IsMinimized, IsMaximized;
  Rect NormalFrame; // when it isn't maximized
} Window;

#define WINDOW_HEADER_HEIGHT 52
#define WINDOW_RADIUS 20
#define WINDOW_INNER_RADIUS 6
#define WINDOW_GAP 8 // between the sidebar and the content

Rect WINDOW_GetContent(const Window *window);
Rect WINDOW_GetSidebar(const Window *window);

// Shows it in front of the others; this window gets the keys
void WINDOW_Open(Window *window);
void WINDOW_Close(Window *window);
bool WINDOW_IsFocused(const Window *window);

// Draws it again soon
void WINDOW_Invalidate(const Window *window);
void WINDOW_InvalidatePart(const Window *window, Rect part); // relative to the content
