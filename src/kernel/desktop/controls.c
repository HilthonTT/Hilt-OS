#include "controls.h"
#include "window.h"

#define BADGE_SIZE 24
#define CARD_RADIUS 16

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

void CONTROL_DrawSidebarItem(Rect sidebar, int index, SymbolId symbol, uint32_t color, const char *label, bool isSelected)
{
  Rect rect = CONTROL_Place(sidebar, CONTROL_GetSidebarItem(sidebar.Width, index));
  if (isSelected)
  {
    GFX_FillGradient(rect, CORNERS_All(rect.Height / 2), 0x48FFFFFF, 0x26FFFFFF);
    GFX_DrawOutline(rect, CORNERS_All(rect.Height / 2), 0x28FFFFFF);
  }

  Rect badge = {rect.X + 7, rect.Y + (rect.Height - BADGE_SIZE) / 2, BADGE_SIZE, BADGE_SIZE};
  GFX_FillGradient(badge, CORNERS_All(BADGE_SIZE / 2), GFX_MixColors(color, 0xFFFFFFFF, 40), color);
  SYMBOL_Draw(symbol, badge.X + 4, badge.Y + 4, 0xFFFFFFFF);
  GFX_DrawTextLimited(badge.X + BADGE_SIZE + 10, rect.Y + (rect.Height - FONT_GetLineHeight(FONT_NORMAL)) / 2,
                      rect.Width - BADGE_SIZE - 27, FONT_NORMAL, isSelected ? UI_STRONG : UI_MUTED, label);
}

void CONTROL_DrawButton(Rect rect, ButtonStyle style, const char *label)
{
  Corners corners = CORNERS_All(rect.Height / 2);
  if (style == BUTTON_PRIMARY)
  {
    GFX_FillGradient(rect, corners, 0xFFFFFFFF, 0xFFE9E9EC);
  }
  else if (style == BUTTON_DANGER)
  {
    GFX_FillGradient(rect, corners, UI_ACCENT, UI_ACCENT_DARK);
  }
  else
  {
    GFX_FillGradient(rect, corners, 0x30FFFFFF, 0x1CFFFFFF);
    GFX_DrawOutline(rect, corners, 0x20FFFFFF);
  }
  GFX_DrawTextCentered(rect, FONT_BOLD, (style == BUTTON_PRIMARY) ? UI_DARK : UI_STRONG, label);
}

void CONTROL_DrawRoundButton(Rect rect, SymbolId symbol, bool isEnabled)
{
  GFX_FillGradient(rect, CORNERS_All(rect.Height / 2), 0x2AFFFFFF, 0x16FFFFFF);
  GFX_DrawOutline(rect, CORNERS_All(rect.Height / 2), 0x20FFFFFF);
  SYMBOL_Draw(symbol, rect.X + (rect.Width - SYMBOL_SIZE) / 2, rect.Y + (rect.Height - SYMBOL_SIZE) / 2,
              isEnabled ? UI_STRONG : 0x50FFFFFF);
}

void CONTROL_DrawCard(Rect rect, bool isFirst, bool isLast)
{
  int top = isFirst ? CARD_RADIUS : 3;
  int bottom = isLast ? CARD_RADIUS : 3;
  Corners corners = {top, top, bottom, bottom};
  GFX_FillGradient(rect, corners, UI_CARD, UI_CARD);
  GFX_DrawOutline(rect, corners, 0x16FFFFFF);
}
