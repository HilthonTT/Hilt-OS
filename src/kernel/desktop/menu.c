#include "menu.h"
#include <core/minmax.h>
#include <drivers/keyboard.h>
#include <stddef.h>

#define WIDTH 230
#define PADDING 5
#define ITEM_HEIGHT 32
#define GROUP_GAP 9

static MenuItem g_Items[MENU_MAX_ITEMS];
static int g_Count = 0;
static int g_Selected = -1; // the one under the mouse, or chosen with the keyboard
static void (*g_OnSelect)(int id);

static void Draw(Window *window, Rect content);
static void OnClick(Window *window, int x, int y);
static void OnMouseMove(Window *window, int x, int y);
static void OnKey(Window *window, int key);

Window g_MenuWindow = {
    .Title = "Menu",
    .Frame = {0, 0, WIDTH, ITEM_HEIGHT},
    .Popup = POPUP_FREE,
    .Draw = Draw,
    .OnClick = OnClick,
    .OnMouseMove = OnMouseMove,
    .OnKey = OnKey,
};

static Rect GetItem(int index)
{
  int y = PADDING + index * ITEM_HEIGHT;
  for (int i = 0; i <= index && i < g_Count; i++)
  {
    y += g_Items[i].IsFirstOfGroup ? GROUP_GAP : 0;
  }
  return (Rect){PADDING, y, WIDTH - 2 * PADDING, ITEM_HEIGHT};
}

void MENU_Open(int x, int y, const MenuItem *items, int count, void (*onSelect)(int id))
{
  WINDOW_Close(&g_MenuWindow);
  g_Count = min(count, MENU_MAX_ITEMS);
  for (int i = 0; i < g_Count; i++)
  {
    g_Items[i] = items[i];
  }
  g_Selected = -1;
  g_OnSelect = onSelect;

  Rect last = GetItem(g_Count - 1);
  g_MenuWindow.Frame = (Rect){x, y, WIDTH, last.Y + last.Height + PADDING};
  WINDOW_Open(&g_MenuWindow);
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  for (int i = 0; i < g_Count; i++)
  {
    const MenuItem *item = &g_Items[i];
    Rect rect = GetItem(i);
    rect.X += content.X;
    rect.Y += content.Y;
    int y = rect.Y + (rect.Height - FONT_GetLineHeight(FONT_NORMAL)) / 2;

    if (item->IsFirstOfGroup)
    {
      GFX_FillRect((Rect){content.X, rect.Y - GROUP_GAP / 2 - 1, content.Width, 1}, UI_LINE);
    }
    if (i == g_Selected)
    {
      GFX_FillRounded(rect, CONTROL_RADIUS, UI_CARD_ACTIVE);
    }
    GFX_DrawText(rect.X + 12, y, FONT_NORMAL, item->IsDisabled ? UI_MUTED : UI_STRONG, item->Label);
    if (item->Shortcut != NULL)
    {
      GFX_DrawTextRight(rect.X + rect.Width - 12, y + 1, FONT_SMALL, UI_MUTED, item->Shortcut);
    }
  }
}

static void Select(int index)
{
  if (index != g_Selected)
  {
    g_Selected = index;
    WINDOW_Invalidate(&g_MenuWindow);
  }
}

static void OnMouseMove(Window *window, int x, int y)
{
  (void)window;
  for (int i = 0; i < g_Count; i++)
  {
    if (RECT_Contains(GetItem(i), x, y))
    {
      Select(g_Items[i].IsDisabled ? -1 : i);
      return;
    }
  }
}

static void Accept(int index)
{
  if (index >= 0 && !g_Items[index].IsDisabled)
  {
    WINDOW_Close(&g_MenuWindow); // first, because the action can open something else
    g_OnSelect(g_Items[index].Id);
  }
}

static void OnClick(Window *window, int x, int y)
{
  (void)window;
  for (int i = 0; i < g_Count; i++)
  {
    if (RECT_Contains(GetItem(i), x, y))
    {
      Accept(i);
      return;
    }
  }
}

static void Move(int step)
{
  int index = (g_Selected < 0 && step < 0) ? 0 : g_Selected;
  for (int i = 0; i < g_Count; i++)
  {
    index = (index + step + g_Count) % g_Count;
    if (!g_Items[index].IsDisabled)
    {
      Select(index);
      return;
    }
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  switch (key)
  {
  case KEY_UP:
    Move(-1);
    break;
  case KEY_DOWN:
    Move(1);
    break;
  case '\n':
    Accept(g_Selected);
    break;
  case KEY_ESCAPE:
    WINDOW_Close(&g_MenuWindow);
    break;
  }
}
