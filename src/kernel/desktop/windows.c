#include "apps/apps.h"
#include "dialog.h"
#include "icons.h"
#include "manager.h"
#include "menu.h"
#include <core/arrays.h>
#include <core/minmax.h>
#include <process/process.h>
#include <stddef.h>

// The windows: their order, position and frames

#define KERNEL_WINDOW_COUNT 11
#define MAX_WINDOWS (KERNEL_WINDOW_COUNT + PROCESS_MAX_COUNT)
#define SHADOW_SIZE 28
#define SCREEN_MARGIN 8
#define TILE_GAP 8
#define CASCADE_STEP 32 // between the positions of new windows
#define CASCADE_COUNT 5
#define MIN_WIDTH 460 // when changing the size
#define MIN_HEIGHT 280

#define BUTTON_WIDTH 44
#define GRIP_SIZE 16 // at the bottom right corner, to change the size
#define EDGE_SIZE 3  // of the screen, for snapping

// From the back to the front. The windows of the kernel are always here, even if they are
// closed; those of the programs are added after them.
static Window *g_Windows[MAX_WINDOWS] = {
    &g_LauncherWindow, &g_PowerWindow, &g_TodayWindow, &g_SettingsWindow, &g_MonitorWindow,
    &g_PaintWindow, &g_PicturesWindow, &g_FilesWindow, &g_TerminalWindow,
    &g_MenuWindow, &g_DialogWindow};
static int g_Count = KERNEL_WINDOW_COUNT;
static int g_Workspace = 0;
static Window *g_LastFocused = NULL; // to notice when it changes

// What the mouse is doing while its button is pressed
typedef enum
{
  DRAG_NONE,
  DRAG_MOVE,
  DRAG_RESIZE,
  DRAG_CONTENT,
} DragKind;

static DragKind g_Drag = DRAG_NONE;
static Window *g_Dragged;
static int g_DragX, g_DragY; // position of the mouse in the window, or relative to its corner
static Rect g_DragStart; // where the window was, when it is moved
static int g_SnapPreview = -1; // where the window goes when the button is released

static const Window *g_HoveredWindow = NULL;
static int g_HoveredButton = -1;

// ---- Areas ----

static Rect GetWorkArea(void)
{
  Rect screen = DESKTOP_GetScreen();
  return RECT_Grow((Rect){0, 0, screen.Width, screen.Height - TASKBAR_HEIGHT}, -SCREEN_MARGIN);
}

static Rect GetSnapArea(SnapPosition position)
{
  Rect area = GetWorkArea();
  if (position != SNAP_FULL)
  {
    int width = (area.Width - TILE_GAP) / 2;
    area.X = (position == SNAP_LEFT) ? area.X : area.X + area.Width - width;
    area.Width = width;
  }
  return area;
}

static void InvalidateFrame(const Window *window)
{
  DESKTOP_Invalidate(RECT_Grow(window->Frame, SHADOW_SIZE));
}

static bool IsVisible(const Window *window)
{
  return window->IsOpen && !window->IsMinimized && window->Workspace == g_Workspace;
}

static int GetHeaderHeight(const Window *window)
{
  return (window->Popup != POPUP_NONE) ? 0 : WINDOW_HEADER_HEIGHT;
}

Rect WINDOW_GetContent(const Window *window)
{
  Rect frame = window->Frame;
  int left = (window->SidebarWidth > 0) ? window->SidebarWidth + WINDOW_GAP : 0;
  int top = GetHeaderHeight(window);
  return (Rect){frame.X + left, frame.Y + top, frame.Width - left, frame.Height - top};
}

Rect WINDOW_GetSidebar(const Window *window)
{
  Rect frame = window->Frame;
  int top = GetHeaderHeight(window);
  return (Rect){frame.X, frame.Y + top, window->SidebarWidth, frame.Height - top};
}

void WINDOW_InvalidatePart(const Window *window, Rect part)
{
  if (IsVisible(window))
  {
    Rect content = WINDOW_GetContent(window);
    part.X += content.X;
    part.Y += content.Y;
    DESKTOP_Invalidate(RECT_Intersect(part, content));
  }
}

void WINDOW_Invalidate(const Window *window)
{
  if (IsVisible(window))
  {
    DESKTOP_Invalidate(window->Frame);
  }
}

// ---- Order ----

Window *WINDOWS_GetFocused(void)
{
  for (int i = g_Count - 1; i >= 0; i--)
  {
    if (IsVisible(g_Windows[i]))
    {
      return g_Windows[i];
    }
  }
  return NULL;
}

bool WINDOW_IsFocused(const Window *window)
{
  return WINDOWS_GetFocused() == window;
}

Window *WINDOWS_GetOpen(int index)
{
  for (int i = g_Count - 1; i >= 0; i--)
  {
    if (g_Windows[i]->IsOpen && g_Windows[i]->Popup == POPUP_NONE && index-- == 0)
    {
      return g_Windows[i];
    }
  }
  return NULL;
}

// Moves it to the end of the list (the front), or to the beginning. The order of the
// others doesn't change.
static void Reorder(Window *window, bool toFront)
{
  int index = 0;
  while (g_Windows[index] != window)
  {
    index++;
  }

  int target = toFront ? g_Count - 1 : 0;
  int step = toFront ? 1 : -1;
  for (; index != target; index += step)
  {
    g_Windows[index] = g_Windows[index + step];
  }
  g_Windows[target] = window;
}

// After it isn't visible anymore
static void Hide(Window *window)
{
  InvalidateFrame(window);
  Reorder(window, false);
  TASKBAR_Invalidate();

  Window *focused = WINDOWS_GetFocused();
  if (focused != NULL)
  {
    InvalidateFrame(focused); // it looks active now
  }
}

void WINDOWS_Minimize(Window *window)
{
  window->IsMinimized = true;
  Hide(window);
}

void WINDOW_Close(Window *window)
{
  if (window->IsOpen && (window->OnClose == NULL || window->OnClose(window)))
  {
    window->IsOpen = false;
    window->IsMinimized = false;
    Hide(window);
  }
}

static void PlaceWindow(Window *window)
{
  Rect area = GetWorkArea();
  Rect *frame = &window->Frame;
  if (window->Popup == POPUP_CENTER || window->Popup == POPUP_CORNER)
  {
    frame->X = (window->Popup == POPUP_CENTER) ? area.X + (area.Width - frame->Width) / 2 : area.X + area.Width;
    frame->Y = area.Y + area.Height;
  }
  frame->X = max(min(frame->X, area.X + area.Width - frame->Width), area.X);
  frame->Y = max(min(frame->Y, area.Y + area.Height - frame->Height), area.Y);
}

void WINDOW_Open(Window *window)
{
  bool wasOpen = window->IsOpen;
  Window *focused = WINDOWS_GetFocused();
  if (focused == window)
  {
    return;
  }

  if (!wasOpen || window->Popup != POPUP_NONE)
  {
    window->Workspace = g_Workspace;
  }
  if (focused != NULL)
  {
    InvalidateFrame(focused); // it doesn't look active anymore
    if (focused->Popup != POPUP_NONE)
    {
      WINDOW_Close(focused);
    }
  }
  if (window->Workspace != g_Workspace)
  {
    WINDOWS_SetWorkspace(window->Workspace);
  }

  Reorder(window, true);
  window->IsOpen = true;
  window->IsMinimized = false;
  if (!wasOpen && window->OnOpen != NULL)
  {
    window->OnOpen(window);
  }
  if (window->Popup != POPUP_NONE)
  {
    PlaceWindow(window);
  }
  InvalidateFrame(window);
  TASKBAR_Invalidate();
}

// In the middle, and the next ones around it
static void Cascade(Window *window)
{
  static int position = 0;
  Rect area = GetWorkArea();
  int offset = ((position++ + CASCADE_COUNT / 2) % CASCADE_COUNT - CASCADE_COUNT / 2) * CASCADE_STEP;
  window->Frame.X = area.X + (area.Width - window->Frame.Width) / 2 + offset;
  window->Frame.Y = area.Y + (area.Height - window->Frame.Height) / 2 + offset;
  PlaceWindow(window);
}

bool WINDOW_Add(Window *window)
{
  Rect area = GetWorkArea();
  if (g_Count == MAX_WINDOWS || window->Frame.Width > area.Width || window->Frame.Height > area.Height)
  {
    return false;
  }
  Cascade(window);
  g_Windows[g_Count++] = window;
  Reorder(window, false);
  return true;
}

void WINDOW_Remove(Window *window)
{
  SWITCHER_Cancel(); // it could be in the list
  window->IsOpen = false;
  Hide(window);
  Reorder(window, true);
  g_Count--;

  if (g_Dragged == window)
  {
    g_Drag = DRAG_NONE;
    g_Dragged = NULL;
  }
  if (g_LastFocused == window)
  {
    g_LastFocused = NULL;
  }
  if (g_HoveredWindow == window)
  {
    g_HoveredWindow = NULL;
    g_HoveredButton = -1;
  }
}

void WINDOWS_Initialize(void)
{
  Rect area = GetWorkArea();
  for (int i = 0; i < g_Count; i++)
  {
    Window *window = g_Windows[i];
    if (window->Popup == POPUP_NONE)
    {
      window->Frame.X = area.X + (area.Width - window->Frame.Width) / 2;
      window->Frame.Y = area.Y + (area.Height - window->Frame.Height) / 2;
    }
    PlaceWindow(window);
  }
}

// ---- Size ----

static void SetFrame(Window *window, Rect frame)
{
  bool hasNewSize = frame.Width != window->Frame.Width || frame.Height != window->Frame.Height;
  InvalidateFrame(window);
  window->Frame = frame;
  InvalidateFrame(window);
  if (hasNewSize && window->OnResize != NULL)
  {
    window->OnResize(window);
  }
}

// Fills the area, or goes to its middle if the size can't change
static void MoveTo(Window *window, Rect area)
{
  if (!window->IsSnapped)
  {
    window->NormalFrame = window->Frame;
    window->IsSnapped = true;
  }

  Rect frame = area;
  if (!window->CanResize)
  {
    Rect limits = GetWorkArea();
    frame = window->Frame;
    frame.X = area.X + (area.Width - frame.Width) / 2;
    frame.Y = area.Y + (area.Height - frame.Height) / 2;
    frame.X = max(min(frame.X, limits.X + limits.Width - frame.Width), limits.X);
    frame.Y = max(min(frame.Y, limits.Y + limits.Height - frame.Height), limits.Y);
  }
  SetFrame(window, frame);
}

void WINDOWS_Snap(Window *window, SnapPosition position)
{
  MoveTo(window, GetSnapArea(position));
}

void WINDOWS_Restore(Window *window)
{
  if (window->IsSnapped)
  {
    window->IsSnapped = false;
    SetFrame(window, window->NormalFrame);
  }
}

static void ToggleMaximized(Window *window)
{
  if (window->IsSnapped)
  {
    WINDOWS_Restore(window);
  }
  else
  {
    WINDOWS_Snap(window, SNAP_FULL);
  }
}

static bool CanTile(const Window *window)
{
  return IsVisible(window) && window->Popup == POPUP_NONE && window->CanResize;
}

void WINDOWS_TileAll(void)
{
  Rect area = GetWorkArea();
  int count = 0;
  for (int i = 0; i < g_Count; i++)
  {
    count += CanTile(g_Windows[i]);
  }
  if (count == 0)
  {
    return;
  }

  int columns = 1;
  while (columns * columns < count)
  {
    columns++;
  }
  int rows = (count + columns - 1) / columns;
  int index = 0;

  // the one in front is the first
  for (int i = g_Count - 1; i >= 0; i--)
  {
    if (!CanTile(g_Windows[i]))
    {
      continue;
    }
    int row = index / columns;
    int inRow = (row == rows - 1) ? count - row * columns : columns; // the last row can have less
    int width = (area.Width - (inRow - 1) * TILE_GAP) / inRow;
    int height = (area.Height - (rows - 1) * TILE_GAP) / rows;
    MoveTo(g_Windows[i], (Rect){area.X + index % columns * (width + TILE_GAP), area.Y + row * (height + TILE_GAP), width, height});
    index++;
  }
}

// ---- Workspaces ----

int WINDOWS_GetWorkspace(void)
{
  return g_Workspace;
}

void WINDOWS_SetWorkspace(int workspace)
{
  if (workspace != g_Workspace)
  {
    // otherwise, menus would still be there when coming back
    Window *focused = WINDOWS_GetFocused();
    if (focused != NULL && focused->Popup != POPUP_NONE)
    {
      WINDOW_Close(focused);
    }
    g_Workspace = workspace;
    DESKTOP_Invalidate(DESKTOP_GetScreen());
  }
}

void WINDOWS_MoveToWorkspace(Window *window, int workspace)
{
  window->Workspace = workspace;
  WINDOWS_SetWorkspace(workspace);
}

bool WINDOWS_IsWorkspaceUsed(int workspace)
{
  for (int i = 0; i < g_Count; i++)
  {
    if (g_Windows[i]->IsOpen && g_Windows[i]->Workspace == workspace && g_Windows[i]->Popup == POPUP_NONE)
    {
      return true;
    }
  }
  return false;
}

// ---- Buttons ----

// from right to left; the last one isn't for all the windows
static void (*const g_ButtonActions[])(Window *window) = {WINDOW_Close, WINDOWS_Minimize, ToggleMaximized};

static int GetButtonCount(const Window *window)
{
  return (window->Popup != POPUP_NONE) ? 0 : window->CanResize ? 3 : 2;
}

static Rect GetButton(const Window *window, int index)
{
  // the button to maximize is between the others
  int position = (window->CanResize && index > 0) ? 3 - index : index;
  Rect frame = window->Frame;
  return (Rect){frame.X + frame.Width - (position + 1) * BUTTON_WIDTH, frame.Y, BUTTON_WIDTH, WINDOW_HEADER_HEIGHT};
}

static int FindButton(const Window *window, int x, int y)
{
  for (int i = 0; i < GetButtonCount(window); i++)
  {
    if (RECT_Contains(GetButton(window, i), x, y))
    {
      return i;
    }
  }
  return -1;
}

static void DrawButtons(const Window *window, bool isFocused)
{
  for (int i = 0; i < GetButtonCount(window); i++)
  {
    Rect button = GetButton(window, i);
    bool isHovered = g_HoveredWindow == window && g_HoveredButton == i;
    bool isClose = i == 0;
    SymbolId symbol = isClose ? SYMBOL_CLOSE : (i == 1) ? SYMBOL_MINIMIZE : window->IsSnapped ? SYMBOL_RESTORE : SYMBOL_MAXIMIZE;

    if (isHovered)
    {
      uint32_t color = isClose ? 0xFFC93A32 : UI_CARD_ACTIVE;
      GFX_FillGradient(button, (Corners){0, isClose ? WINDOW_RADIUS : 0, 0, 0}, color, color);
    }
    SYMBOL_Draw(symbol, button.X + (BUTTON_WIDTH - SYMBOL_SIZE) / 2, button.Y + (WINDOW_HEADER_HEIGHT - SYMBOL_SIZE) / 2,
                (isHovered && isClose) ? 0xFFFFFFFF : isFocused ? UI_STRONG : UI_MUTED);
  }
}

// ---- Drawing ----

static void DrawPart(Window *window, Rect area, Rect dirty, void (*draw)(Window *window, Rect area))
{
  Rect clip = RECT_Intersect(area, dirty);
  if (!RECT_IsEmpty(clip) && draw != NULL)
  {
    GFX_SetClip(clip);
    draw(window, area);
    GFX_SetClip(dirty);
  }
}

static void DrawHeader(const Window *window, bool isFocused)
{
  Rect frame = window->Frame;
  int y = frame.Y + (WINDOW_HEADER_HEIGHT - FONT_GetLineHeight(FONT_BOLD)) / 2;
  int right = GetButton(window, GetButtonCount(window) - 1).X - 12;
  int x = frame.X + 16;

  if (window->CanResize)
  {
    right = min(right, GetButton(window, 1).X - 12);
  }
  GFX_DrawTextLimited(x, y, right - x, FONT_BOLD, isFocused ? UI_STRONG : UI_MUTED, window->Title);
  if (window->SidebarWidth > 0 && window->Heading != NULL)
  {
    x = max(x + FONT_GetTextWidth(FONT_BOLD, window->Title) + 14, frame.X + window->SidebarWidth + 18);
    GFX_DrawTextLimited(x, y, right - x, FONT_NORMAL, UI_MUTED, window->Heading);
  }
  DrawButtons(window, isFocused);
}

static void DrawWindow(Window *window, Rect dirty)
{
  Rect frame = window->Frame;
  Rect content = WINDOW_GetContent(window);
  bool isFocused = WINDOW_IsFocused(window);
  bool isPopup = window->Popup != POPUP_NONE;
  bool hasSidebar = window->SidebarWidth > 0;
  uint32_t glass = isFocused ? UI_GLASS : UI_GLASS_INACTIVE;

  if (RECT_IsEmpty(RECT_Intersect(RECT_Grow(frame, SHADOW_SIZE), dirty)))
  {
    return;
  }

  GFX_DrawShadow(frame, WINDOW_RADIUS, SHADOW_SIZE, isFocused ? UI_SHADOW : UI_SHADOW / 2);
  if (isPopup)
  {
    GFX_DrawGlass(frame, CORNERS_All(WINDOW_RADIUS), glass, glass);
  }
  else
  {
    // the glass can only be seen at the top and at the left
    Rect header = {frame.X, frame.Y, frame.Width, WINDOW_HEADER_HEIGHT};
    GFX_DrawGlass(header, (Corners){WINDOW_RADIUS, WINDOW_RADIUS, 0, 0}, glass, glass);
    if (hasSidebar)
    {
      Rect sidebar = WINDOW_GetSidebar(window);
      sidebar.Width += WINDOW_GAP + WINDOW_RADIUS; // also behind the corner of the content
      GFX_DrawGlass(sidebar, (Corners){0, 0, WINDOW_RADIUS, 0}, glass, glass);
    }
    GFX_FillGradient(content, (Corners){hasSidebar ? WINDOW_RADIUS : 0, 0, hasSidebar ? 0 : WINDOW_RADIUS, WINDOW_RADIUS}, UI_PLATE, UI_PLATE);
    if (dirty.Y < content.Y)
    {
      DrawHeader(window, isFocused);
    }
  }
  DrawPart(window, WINDOW_GetSidebar(window), dirty, window->DrawSidebar);
  DrawPart(window, content, dirty, window->Draw);
  GFX_DrawOutline(frame, CORNERS_All(WINDOW_RADIUS), UI_LINE);
}

void WINDOWS_Draw(Rect dirty)
{
  const Window *focused = WINDOWS_GetFocused();
  for (int i = 0; i < g_Count; i++)
  {
    if (!IsVisible(g_Windows[i]))
    {
      continue;
    }
    if (g_SnapPreview >= 0 && g_Windows[i] == focused) // under the window that is moving
    {
      Rect area = GetSnapArea(g_SnapPreview);
      GFX_DrawGlass(area, CORNERS_All(WINDOW_RADIUS), 0x60808088, 0x60808088);
      GFX_DrawOutline(area, CORNERS_All(WINDOW_RADIUS), 0x90FFFFFF);
    }
    DrawWindow(g_Windows[i], dirty);
  }
}

// ---- Mouse ----

static Rect GetGrip(const Window *window)
{
  Rect frame = window->Frame;
  return (Rect){frame.X + frame.Width - GRIP_SIZE, frame.Y + frame.Height - GRIP_SIZE, GRIP_SIZE, GRIP_SIZE};
}

static void PressWindow(Window *window, int x, int y, MouseButton button)
{
  Rect content = WINDOW_GetContent(window);
  Rect sidebar = WINDOW_GetSidebar(window);
  int buttonIndex = FindButton(window, x, y);

  if (button == MOUSE_RIGHT)
  {
    if (RECT_Contains(content, x, y) && window->OnRightClick != NULL)
    {
      window->OnRightClick(window, x - content.X, y - content.Y);
    }
  }
  else if (buttonIndex >= 0)
  {
    g_ButtonActions[buttonIndex](window);
  }
  else if (window->CanResize && RECT_Contains(GetGrip(window), x, y))
  {
    g_Drag = DRAG_RESIZE;
    g_Dragged = window;
    g_DragX = window->Frame.X + window->Frame.Width - x;
    g_DragY = window->Frame.Y + window->Frame.Height - y;
  }
  else if (y < content.Y)
  {
    g_Drag = DRAG_MOVE;
    g_DragStart = window->IsSnapped ? window->NormalFrame : window->Frame;
    g_Dragged = window;
    g_DragX = x - window->Frame.X;
    g_DragY = y - window->Frame.Y;
  }
  else if (RECT_Contains(content, x, y))
  {
    g_Drag = (window->OnDrag != NULL) ? DRAG_CONTENT : DRAG_NONE;
    g_Dragged = window;
    if (window->OnClick != NULL)
    {
      window->OnClick(window, x - content.X, y - content.Y);
    }
  }
  else if (RECT_Contains(sidebar, x, y) && window->OnSidebarClick != NULL)
  {
    window->OnSidebarClick(window, x - sidebar.X, y - sidebar.Y);
  }
}

void WINDOWS_Press(int x, int y, MouseButton button)
{
  for (int i = g_Count - 1; i >= 0; i--)
  {
    Window *window = g_Windows[i];
    if (IsVisible(window) && RECT_Contains(window->Frame, x, y))
    {
      WINDOW_Open(window); // in front of the others
      PressWindow(window, x, y, button);
      return;
    }
  }

  // nothing: popups close
  Window *focused = WINDOWS_GetFocused();
  if (focused != NULL && focused->Popup != POPUP_NONE)
  {
    WINDOW_Close(focused);
  }
}

static void SetSnapPreview(int position)
{
  if (position != g_SnapPreview)
  {
    g_SnapPreview = position;
    DESKTOP_Invalidate(GetSnapArea(SNAP_FULL));
  }
}

static void MoveWindow(int x, int y)
{
  Window *window = g_Dragged;
  Rect screen = DESKTOP_GetScreen();

  if (window->IsSnapped)
  {
    // it gets its old size, and stays under the mouse
    int width = window->Frame.Width;
    window->IsSnapped = false;
    if (window->CanResize)
    {
      g_DragX = g_DragX * window->NormalFrame.Width / width;
      SetFrame(window, (Rect){window->Frame.X, window->Frame.Y, window->NormalFrame.Width, window->NormalFrame.Height});
    }
  }

  InvalidateFrame(window);
  window->Frame.X = x - g_DragX;
  window->Frame.Y = max(min(y - g_DragY, screen.Height - TASKBAR_HEIGHT - WINDOW_HEADER_HEIGHT), 0); // the title must stay visible
  InvalidateFrame(window);

  SetSnapPreview((x < EDGE_SIZE) ? SNAP_LEFT : (x >= screen.Width - EDGE_SIZE) ? SNAP_RIGHT
                 : (y < EDGE_SIZE && window->CanResize) ? SNAP_FULL : -1);
}

static void ResizeWindow(int x, int y)
{
  Rect area = GetWorkArea();
  Rect frame = g_Dragged->Frame;
  frame.Width = max(min(x + g_DragX, area.X + area.Width) - frame.X, MIN_WIDTH);
  frame.Height = max(min(y + g_DragY, area.Y + area.Height) - frame.Y, MIN_HEIGHT);
  g_Dragged->IsSnapped = false;
  SetFrame(g_Dragged, frame);
}

static void UpdateHovered(int x, int y)
{
  Window *hovered = NULL;
  int button = -1;
  for (int i = g_Count - 1; i >= 0 && hovered == NULL; i--)
  {
    if (IsVisible(g_Windows[i]) && RECT_Contains(g_Windows[i]->Frame, x, y))
    {
      hovered = g_Windows[i];
      button = FindButton(hovered, x, y);
    }
  }

  if (hovered != g_HoveredWindow || button != g_HoveredButton)
  {
    if (g_HoveredWindow != NULL && g_HoveredButton >= 0)
    {
      DESKTOP_Invalidate(GetButton(g_HoveredWindow, g_HoveredButton));
    }
    if (button >= 0)
    {
      DESKTOP_Invalidate(GetButton(hovered, button));
    }
    g_HoveredWindow = hovered;
    g_HoveredButton = button;
  }
  if (hovered != NULL && hovered->OnMouseMove != NULL)
  {
    Rect content = WINDOW_GetContent(hovered);
    hovered->OnMouseMove(hovered, x - content.X, y - content.Y);
  }
}

void WINDOWS_MoveMouse(int x, int y)
{
  Rect content;
  switch (g_Drag)
  {
  case DRAG_NONE:
    UpdateHovered(x, y);
    break;
  case DRAG_MOVE:
    MoveWindow(x, y);
    break;
  case DRAG_RESIZE:
    ResizeWindow(x, y);
    break;
  case DRAG_CONTENT:
    content = WINDOW_GetContent(g_Dragged);
    g_Dragged->OnDrag(g_Dragged, x - content.X, y - content.Y);
    break;
  }
}

void WINDOWS_ReleaseMouse(void)
{
  if (g_Drag == DRAG_MOVE && g_SnapPreview >= 0)
  {
    WINDOWS_Snap(g_Dragged, g_SnapPreview);
    g_Dragged->NormalFrame = g_DragStart; // and not at the border of the screen
  }
  SetSnapPreview(-1);
  g_Drag = DRAG_NONE;
  g_Dragged = NULL;
}

// ---- Events ----

void WINDOWS_UpdateFocus(void)
{
  Window *focused = WINDOWS_GetFocused();
  if (focused == g_LastFocused)
  {
    return;
  }
  if (g_LastFocused != NULL && g_LastFocused->OnFocus != NULL)
  {
    g_LastFocused->OnFocus(g_LastFocused, false);
  }
  if (focused != NULL && focused->OnFocus != NULL)
  {
    focused->OnFocus(focused, true);
  }
  g_LastFocused = focused;
}

void WINDOWS_Tick(void)
{
  for (int i = 0; i < g_Count; i++)
  {
    if (g_Windows[i]->IsOpen && g_Windows[i]->OnTick != NULL)
    {
      g_Windows[i]->OnTick(g_Windows[i]);
    }
  }
}
