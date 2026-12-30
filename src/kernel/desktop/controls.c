#include "controls.h"
#include "style.h"

#define MARK_WIDTH 3

Rect CONTROL_GetSidebarItem(int sidebarWidth, int index)
{
  return (Rect){SIDEBAR_PADDING, index * SIDEBAR_ITEM_HEIGHT, sidebarWidth - 2 * SIDEBAR_PADDING, SIDEBAR_ITEM_HEIGHT - 2};
}

int CONTROL_FindSidebarItem(int sidebarWidth, int x, int y)
{
  Rect first = CONTROL_GetSidebarItem(sidebarWidth, 0);
  if (y < 0 || x < first.X || x >= first.X + first.Width)
  {
    return -1;
  }
  return y / SIDEBAR_ITEM_HEIGHT;
}

void CONTROL_DrawSidebarItem(Rect sidebar, int index, SymbolId symbol, const char *label, bool isSelected)
{
  Rect rect = CONTROL_Place(sidebar, CONTROL_GetSidebarItem(sidebar.Width, index));
  if (isSelected)
  {
    GFX_FillRounded(rect, CONTROL_RADIUS, UI_CARD_ACTIVE);
    GFX_FillRounded((Rect){rect.X, rect.Y + 9, MARK_WIDTH, rect.Height - 18}, 1, UI_ACCENT);
  }
  SYMBOL_Draw(symbol, rect.X + 12, rect.Y + (rect.Height - SYMBOL_SIZE) / 2, isSelected ? UI_STRONG : UI_MUTED);
  GFX_DrawTextLimited(rect.X + 38, rect.Y + (rect.Height - FONT_GetLineHeight(FONT_NORMAL)) / 2, rect.Width - 48,
                      FONT_NORMAL, isSelected ? UI_STRONG : UI_TEXT, label);
}

void CONTROL_DrawButton(Rect rect, ButtonStyle style, const char *label)
{
  uint32_t color = (style == BUTTON_PRIMARY) ? UI_ACCENT : UI_CARD_ACTIVE;
  uint32_t textColor = (style == BUTTON_PRIMARY) ? UI_ON_ACCENT : (style == BUTTON_DANGER) ? UI_ERROR : UI_STRONG;

  GFX_FillRounded(rect, CONTROL_RADIUS, color);
  if (style != BUTTON_PRIMARY)
  {
    GFX_DrawOutline(rect, CORNERS_All(CONTROL_RADIUS), UI_LINE);
  }
  GFX_DrawTextCentered(rect, FONT_BOLD, textColor, label);
}

void CONTROL_DrawSymbolButton(Rect rect, SymbolId symbol, bool isEnabled)
{
  GFX_FillRounded(rect, CONTROL_RADIUS, UI_CARD_ACTIVE);
  GFX_DrawOutline(rect, CORNERS_All(CONTROL_RADIUS), UI_LINE);
  SYMBOL_Draw(symbol, rect.X + (rect.Width - SYMBOL_SIZE) / 2, rect.Y + (rect.Height - SYMBOL_SIZE) / 2,
              isEnabled ? UI_STRONG : UI_LINE);
}

void CONTROL_DrawCard(Rect rect, bool isFirst, bool isLast)
{
  int top = isFirst ? WINDOW_RADIUS : 2;
  int bottom = isLast ? WINDOW_RADIUS : 2;
  Corners corners = {top, top, bottom, bottom};
  GFX_FillGradient(rect, corners, UI_CARD, UI_CARD);
  GFX_DrawOutline(rect, corners, UI_LINE);
}
