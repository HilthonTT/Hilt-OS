#pragma once

#include "graphics.h"
#include "icons.h"
#include <stdbool.h>

// Things that several windows have

#define SIDEBAR_ITEM_HEIGHT 38
#define SIDEBAR_PADDING 12

// The items are one under the other. The index doesn't have to exist.
Rect CONTROL_GetSidebarItem(int sidebarWidth, int index);
int CONTROL_FindSidebarItem(int sidebarWidth, int x, int y); // -1 if there isn't any
void CONTROL_DrawSidebarItem(Rect sidebar, int index, SymbolId symbol, uint32_t color, const char *label, bool isSelected);

typedef enum
{
  BUTTON_NORMAL,
  BUTTON_PRIMARY,
  BUTTON_DANGER,
} ButtonStyle;

void CONTROL_DrawButton(Rect rect, ButtonStyle style, const char *label);
void CONTROL_DrawRoundButton(Rect rect, SymbolId symbol, bool isEnabled);

// One of the cards of a group, which are one under the other
void CONTROL_DrawCard(Rect rect, bool isFirst, bool isLast);

// Position on the screen of something in a window
static inline Rect CONTROL_Place(Rect area, Rect rect)
{
  return (Rect){area.X + rect.X, area.Y + rect.Y, rect.Width, rect.Height};
}
