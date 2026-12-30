#pragma once

// For programs with a window. They draw everything with some functions of the desktop:
// see <desktop/graphics.h> and <desktop/controls.h>. The positions are relative to the
// content of the window. Available are:
//   GFX_FillRect, GFX_FillRounded, GFX_FillGradient, GFX_FillCircle, GFX_DrawOutline,
//   GFX_DrawText, GFX_DrawTextLimited, GFX_DrawTextRight, GFX_DrawTextCentered,
//   GFX_SetClip, GFX_GetClip, SYMBOL_Draw, FONT_GetTextWidth, FONT_GetLineHeight,
//   and all of <desktop/controls.h> and <desktop/rect.h>
//
// Nothing changes on the screen until ShowWindow is called, and then it only has what was
// drawn since the last time.

#include <desktop/controls.h>
#include <desktop/graphics.h>
#include <desktop/style.h>
#include <sys/window.h>

// False if there is no desktop
bool CreateWindow(const WindowOptions *options);
void SetWindowHeading(const char *heading); // over the content, next to a sidebar
void ShowWindow(void);

// Waits until something happens. False if nothing did in this time, which can be
// EVENT_WAIT_FOREVER.
bool ReadEvent(WindowEvent *eventOut, uint32_t milliseconds);

// The first event is EVENT_RESIZE. The position of the sidebar, for a content with
// this height:
Rect GetSidebar(int width, int height);
