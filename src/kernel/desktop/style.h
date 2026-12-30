#pragma once

#include <stdint.h>

// How the desktop and its programs look

// ---- Colors ----

// The user chooses them: see themes.h. In programs, this is a copy.
typedef struct
{
  uint32_t Glass, GlassInactive; // over the blurred background: taskbar, menus and titles
  uint32_t Plate;                // where the content of a window is
  uint32_t Line;                 // borders
  uint32_t Card, CardActive;     // things on a plate or on glass
  uint32_t Field;                // where something is written
  uint32_t Strong, Text, Muted;  // text
  uint32_t Accent, OnAccent;     // what is important, and the text on it
  uint32_t Error;
  uint32_t Shadow; // how dark they are, from 0 to 255
} Style;

extern Style g_Style;

#define UI_GLASS (g_Style.Glass)
#define UI_GLASS_INACTIVE (g_Style.GlassInactive)
#define UI_PLATE (g_Style.Plate)
#define UI_LINE (g_Style.Line)
#define UI_CARD (g_Style.Card)
#define UI_CARD_ACTIVE (g_Style.CardActive)
#define UI_FIELD (g_Style.Field)
#define UI_STRONG (g_Style.Strong)
#define UI_TEXT (g_Style.Text)
#define UI_MUTED (g_Style.Muted)
#define UI_ACCENT (g_Style.Accent)
#define UI_ON_ACCENT (g_Style.OnAccent)
#define UI_ERROR (g_Style.Error)
#define UI_SHADOW (g_Style.Shadow)

// ---- Sizes ----

#define TASKBAR_HEIGHT 48
#define WINDOW_HEADER_HEIGHT 40
#define WINDOW_RADIUS 8
#define CONTROL_RADIUS 5
#define WINDOW_GAP 1 // between the sidebar and the content
