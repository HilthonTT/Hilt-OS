#include "desktop.h"
#include "apps/apps.h"
#include "graphics.h"
#include "icons.h"
#include "image.h"
#include "program.h"
#include "wallpaper.h"
#include "widgets.h"
#include "window.h"
#include <core/arrays.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <drivers/console/framebuffer.h>
#include <drivers/keyboard.h>
#include <drivers/mouse.h>
#include <drivers/pit.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <process/thread.h>
#include <stddef.h>
#include <stdio.h>

#define THREAD_STACK_SIZE (32 * 1024)
#define MIN_WIDTH 1000 // of the screen
#define MIN_HEIGHT 700
#define MEMORY_FOR_PROGRAMS (8 * 1024 * 1024)
#define CONFIG_PATH "/desktop.cfg"

#define SHADOW_SIZE 32
#define SCREEN_MARGIN 16
#define TICK_INTERVAL 1000 // milliseconds
#define MAX_DIRTY 16
#define MAX_WINDOWS (6 + PROCESS_MAX_COUNT)
#define CASCADE_STEP 32 // between the positions of new windows
#define CASCADE_COUNT 5

#define DOCK_PADDING 10
#define DOCK_GAP 12
#define DOCK_SEPARATOR 14 // more space between groups
#define DOCK_HEIGHT (ICON_SIZE + 2 * DOCK_PADDING)
#define DOCK_MARGIN 14
#define DOCK_RADIUS 22
#define TOOLTIP_HEIGHT 30

#define BUTTON_SIZE 28 // of the window
#define BUTTON_GAP 5
#define BUTTONS_PADDING 5
#define BUTTONS_MARGIN 9

typedef struct
{
  const char *Label;
  IconId Icon;
  Window *Window; // NULL if it is a program
  const char *Program;
  bool StartsGroup;
} DockItem;

static const DockItem g_Dock[] = {
    {"Programs", ICON_LAUNCHER, &g_LauncherWindow, NULL, false},
    {"Terminal", ICON_TERMINAL, &g_TerminalWindow, NULL, true},
    {"Files", ICON_FILES, &g_FilesWindow, NULL, false},
    {"Notes", ICON_NOTES, NULL, NOTES_PATH, false},
    {"Pictures", ICON_PICTURES, &g_PicturesWindow, NULL, false},
    {"Calculator", ICON_CALCULATOR, NULL, CALCULATOR_PATH, false},
    {"Tetris", ICON_TETRIS, NULL, TETRIS_PATH, false},
    {"Settings", ICON_SETTINGS, &g_SettingsWindow, NULL, false},
    {"Power", ICON_POWER, &g_PowerWindow, NULL, true},
};

// From the back to the front. The windows of the kernel are always here, even if they are
// closed; those of the programs are added after them.
static Window *g_Windows[MAX_WINDOWS] = {
    &g_LauncherWindow, &g_PowerWindow, &g_SettingsWindow,
    &g_PicturesWindow, &g_FilesWindow, &g_TerminalWindow};
static int g_WindowCount = 6;
static Window *g_LastFocused = NULL; // to notice when it changes

static bool g_IsRunning = false;
static bool g_IsPaused = false;
static int g_Width, g_Height;
static uint32_t *g_Pixels, *g_Background, *g_Blurred;
static char g_Wallpaper[FS_MAX_PATH] = WALLPAPER_DEFAULT;
static bool g_IsNewWallpaper = false; // to be loaded by the thread of the desktop

// Areas which have to be drawn again
static Rect g_Dirty[MAX_DIRTY];
static int g_DirtyCount = 0;

static int g_MouseX, g_MouseY;
static bool g_IsButtonDown = false;
static bool g_HasMouse = false;
static Window *g_Dragged = NULL;
static int g_DragX, g_DragY; // position of the mouse in the window
static int g_HoveredItem = -1;

// ---- What has to be drawn ----

static void Invalidate(Rect rect)
{
  rect = RECT_Intersect(rect, (Rect){0, 0, g_Width, g_Height});
  if (RECT_IsEmpty(rect))
  {
    return;
  }

  // together with one that it touches, so nothing is drawn twice
  for (int i = 0; i < g_DirtyCount; i++)
  {
    if (!RECT_IsEmpty(RECT_Intersect(g_Dirty[i], rect)))
    {
      g_Dirty[i] = RECT_Union(g_Dirty[i], rect);
      return;
    }
  }

  if (g_DirtyCount < MAX_DIRTY)
  {
    g_Dirty[g_DirtyCount++] = rect;
  }
  else
  {
    g_Dirty[0] = RECT_Union(g_Dirty[0], rect);
  }
}

static void InvalidateAll(void)
{
  Invalidate((Rect){0, 0, g_Width, g_Height});
}

static void InvalidateFrame(const Window *window)
{
  Invalidate(RECT_Grow(window->Frame, SHADOW_SIZE));
}

static bool IsVisible(const Window *window)
{
  return window->IsOpen && !window->IsMinimized;
}

static int GetHeaderHeight(const Window *window)
{
  return window->IsPopup ? 0 : WINDOW_HEADER_HEIGHT;
}

static Rect GetSidebarPanel(const Window *window)
{
  Rect frame = window->Frame;
  return (Rect){frame.X, frame.Y, window->SidebarWidth, frame.Height};
}

static Rect GetContentPanel(const Window *window)
{
  Rect frame = window->Frame;
  int left = (window->SidebarWidth > 0) ? window->SidebarWidth + WINDOW_GAP : 0;
  return (Rect){frame.X + left, frame.Y, frame.Width - left, frame.Height};
}

static Rect WithoutHeader(const Window *window, Rect panel)
{
  int height = GetHeaderHeight(window);
  return (Rect){panel.X, panel.Y + height, panel.Width, panel.Height - height};
}

Rect WINDOW_GetContent(const Window *window)
{
  return WithoutHeader(window, GetContentPanel(window));
}

Rect WINDOW_GetSidebar(const Window *window)
{
  return WithoutHeader(window, GetSidebarPanel(window));
}

void WINDOW_InvalidatePart(const Window *window, Rect part)
{
  if (IsVisible(window))
  {
    Rect content = WINDOW_GetContent(window);
    part.X += content.X;
    part.Y += content.Y;
    Invalidate(RECT_Intersect(part, content));
  }
}

void WINDOW_Invalidate(const Window *window)
{
  if (IsVisible(window))
  {
    Invalidate(window->Frame);
  }
}

// ---- Windows ----

static Window *GetFocused(void)
{
  Window *last = g_Windows[g_WindowCount - 1];
  return IsVisible(last) ? last : NULL;
}

bool WINDOW_IsFocused(const Window *window)
{
  return GetFocused() == window;
}

static int GetDockWidth(size_t count) // of the first items
{
  int width = 0;
  for (size_t i = 0; i < count; i++)
  {
    width += ICON_SIZE + ((i > 0) ? DOCK_GAP : 0) + (g_Dock[i].StartsGroup ? DOCK_SEPARATOR : 0);
  }
  return width;
}

static Rect GetDockRect(void)
{
  int width = GetDockWidth(SIZE(g_Dock)) + 2 * DOCK_PADDING;
  return (Rect){(g_Width - width) / 2, g_Height - DOCK_HEIGHT - DOCK_MARGIN, width, DOCK_HEIGHT};
}

static void InvalidateDock(void)
{
  Rect rect = RECT_Grow(GetDockRect(), 20);
  rect.Y -= TOOLTIP_HEIGHT;
  rect.Height += TOOLTIP_HEIGHT;
  Invalidate(rect);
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

  int target = toFront ? g_WindowCount - 1 : 0;
  int step = toFront ? 1 : -1;
  for (; index != target; index += step)
  {
    g_Windows[index] = g_Windows[index + step];
  }
  g_Windows[target] = window;
}

// Hides it, but it stays open
static void Hide(Window *window)
{
  InvalidateFrame(window);
  Reorder(window, false);
  InvalidateDock();

  // hidden windows are always behind the visible ones, so this is the next one
  Window *focused = GetFocused();
  if (focused != NULL)
  {
    InvalidateFrame(focused);
  }
}

static void Minimize(Window *window)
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

void WINDOW_Open(Window *window)
{
  bool wasOpen = window->IsOpen;
  Window *focused = GetFocused();
  if (focused == window)
  {
    return;
  }

  Reorder(window, true);
  window->IsOpen = true;
  window->IsMinimized = false;
  if (focused != NULL)
  {
    InvalidateFrame(focused); // it doesn't look active anymore
    if (focused->IsPopup)
    {
      WINDOW_Close(focused);
    }
  }
  if (!wasOpen && window->OnOpen != NULL)
  {
    window->OnOpen(window);
  }
  InvalidateFrame(window);
  InvalidateDock();
}

static void PlaceWindow(Window *window)
{
  Rect *frame = &window->Frame;
  int bottom = GetDockRect().Y - SCREEN_MARGIN;
  if (window->IsPopup)
  {
    frame->X = (g_Width - frame->Width) / 2;
    frame->Y = bottom - frame->Height;
  }
  frame->X = max(min(frame->X, g_Width - SCREEN_MARGIN - frame->Width), SCREEN_MARGIN);
  frame->Y = max(min(frame->Y, bottom - frame->Height), SCREEN_MARGIN);
}

bool WINDOW_Add(Window *window)
{
  static int position = 0;
  Rect *frame = &window->Frame;
  int availableHeight = GetDockRect().Y;

  if (g_WindowCount == MAX_WINDOWS || frame->Width > g_Width - 2 * SCREEN_MARGIN ||
      frame->Height > availableHeight - 2 * SCREEN_MARGIN)
  {
    return false;
  }

  // in the middle, and the next ones around it
  int offset = ((position++ + CASCADE_COUNT / 2) % CASCADE_COUNT - CASCADE_COUNT / 2) * CASCADE_STEP;
  frame->X = (g_Width - frame->Width) / 2 + offset;
  frame->Y = (availableHeight - frame->Height) / 2 + offset;
  PlaceWindow(window);
  g_Windows[g_WindowCount++] = window;
  Reorder(window, false);
  return true;
}

void WINDOW_Remove(Window *window)
{
  window->IsOpen = false;
  Hide(window);
  Reorder(window, true);
  g_WindowCount--;
  InvalidateDock();

  if (g_Dragged == window)
  {
    g_Dragged = NULL;
  }
  if (g_LastFocused == window)
  {
    g_LastFocused = NULL;
  }
}

static void ToggleMaximized(Window *window)
{
  InvalidateFrame(window);
  if (window->IsMaximized)
  {
    window->Frame = window->NormalFrame;
  }
  else
  {
    window->NormalFrame = window->Frame;
    window->Frame = (Rect){SCREEN_MARGIN, SCREEN_MARGIN, g_Width - 2 * SCREEN_MARGIN,
                           GetDockRect().Y - 2 * SCREEN_MARGIN};
  }
  window->IsMaximized = !window->IsMaximized;
  if (window->OnResize != NULL)
  {
    window->OnResize(window);
  }
  InvalidateFrame(window);
}

// ---- Buttons of the windows ----

typedef struct
{
  SymbolId Symbol;
  void (*Action)(Window *window);
} WindowButton;

// from right to left; the last one isn't for all the windows
static const WindowButton g_Buttons[] = {
    {SYMBOL_CLOSE, WINDOW_Close},
    {SYMBOL_MINIMIZE, Minimize},
    {SYMBOL_MAXIMIZE, ToggleMaximized},
};

static int GetButtonCount(const Window *window)
{
  return window->IsPopup ? 0 : window->CanMaximize ? 3 : 2;
}

static Rect GetButton(const Window *window, int index)
{
  Rect frame = window->Frame;
  return (Rect){frame.X + frame.Width - BUTTONS_MARGIN - BUTTONS_PADDING - BUTTON_SIZE - index * (BUTTON_SIZE + BUTTON_GAP),
                frame.Y + BUTTONS_MARGIN + BUTTONS_PADDING, BUTTON_SIZE, BUTTON_SIZE};
}

static void DrawButtons(const Window *window, bool isFocused)
{
  int count = GetButtonCount(window);
  Rect pill = RECT_Grow(RECT_Union(GetButton(window, 0), GetButton(window, count - 1)), BUTTONS_PADDING);

  GFX_FillGradient(pill, CORNERS_All(pill.Height / 2), 0x24FFFFFF, 0x10FFFFFF);
  GFX_DrawOutline(pill, CORNERS_All(pill.Height / 2), 0x20FFFFFF);
  for (int i = 0; i < count; i++)
  {
    Rect button = GetButton(window, i);
    bool isActive = i == 0 && isFocused;
    if (isActive)
    {
      GFX_FillGradient(button, CORNERS_All(BUTTON_SIZE / 2), UI_ACCENT, UI_ACCENT_DARK);
    }
    else
    {
      GFX_FillGradient(button, CORNERS_All(BUTTON_SIZE / 2), 0x60000000, 0x60000000);
    }
    SYMBOL_Draw(g_Buttons[i].Symbol, button.X + 6, button.Y + 6, isFocused ? UI_STRONG : UI_MUTED);
  }
}

// ---- Drawing windows ----

static void DrawPanel(Rect rect, Corners corners, bool isFocused)
{
  // the windows behind are a bit darker
  GFX_DrawGlass(rect, corners, isFocused ? UI_GLASS_TOP : 0xC824252B, UI_GLASS_BOTTOM);
  GFX_DrawOutline(rect, corners, UI_OUTLINE);
}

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

static void DrawWindow(Window *window, Rect dirty)
{
  Rect frame = window->Frame;
  Rect panel = GetContentPanel(window);
  bool isFocused = WINDOW_IsFocused(window);
  bool hasSidebar = window->SidebarWidth > 0;
  const int outer = WINDOW_RADIUS, inner = hasSidebar ? WINDOW_INNER_RADIUS : WINDOW_RADIUS;
  int textY = frame.Y + (WINDOW_HEADER_HEIGHT - FONT_GetLineHeight(FONT_BOLD)) / 2 + 2;
  uint32_t textColor = isFocused ? UI_STRONG : UI_MUTED;

  if (RECT_IsEmpty(RECT_Intersect(RECT_Grow(frame, SHADOW_SIZE), dirty)))
  {
    return;
  }

  GFX_DrawShadow(frame, WINDOW_RADIUS, SHADOW_SIZE, isFocused ? 130 : 80);
  if (hasSidebar)
  {
    // what is behind the window can't be seen between the panels
    GFX_DrawGlass((Rect){frame.X + window->SidebarWidth - 4, frame.Y + 1, WINDOW_GAP + 8, frame.Height - 2}, CORNERS_All(0), 0x90101115, 0x90101115);
    DrawPanel(GetSidebarPanel(window), (Corners){outer, inner, outer, inner}, isFocused);
    GFX_DrawText(frame.X + 22, textY, FONT_BOLD, textColor, window->Title);
  }
  DrawPanel(panel, (Corners){inner, outer, inner, outer}, isFocused);

  if (!window->IsPopup && dirty.Y < frame.Y + WINDOW_HEADER_HEIGHT)
  {
    const char *heading = hasSidebar ? window->Heading : window->Title;
    if (heading != NULL)
    {
      GFX_DrawTextLimited(panel.X + 22, textY, panel.Width - 170, FONT_BOLD, textColor, heading);
    }
    DrawButtons(window, isFocused);
  }

  DrawPart(window, WINDOW_GetSidebar(window), dirty, window->DrawSidebar);
  DrawPart(window, WINDOW_GetContent(window), dirty, window->Draw);
}

// ---- Dock ----

static Rect GetDockItem(int index)
{
  Rect dock = GetDockRect();
  return (Rect){dock.X + DOCK_PADDING + GetDockWidth(index + 1) - ICON_SIZE, dock.Y + DOCK_PADDING, ICON_SIZE, ICON_SIZE};
}

static Window *GetDockWindow(int index) // NULL if the program isn't running
{
  return (g_Dock[index].Program != NULL) ? PROGRAM_FindWindow(g_Dock[index].Program) : g_Dock[index].Window;
}

static int FindDockItem(int x, int y)
{
  for (size_t i = 0; i < SIZE(g_Dock); i++)
  {
    if (RECT_Contains(RECT_Grow(GetDockItem(i), DOCK_GAP / 2), x, y))
    {
      return i;
    }
  }
  return -1;
}

static void DrawDock(Rect dirty)
{
  Rect dock = GetDockRect();

  if (dirty.Y + dirty.Height < dock.Y - DOCK_MARGIN - TOOLTIP_HEIGHT)
  {
    return;
  }

  GFX_DrawShadow(dock, DOCK_RADIUS, 20, 90);
  GFX_DrawGlass(dock, CORNERS_All(DOCK_RADIUS), UI_GLASS_TOP, UI_GLASS_BOTTOM);
  GFX_DrawOutline(dock, CORNERS_All(DOCK_RADIUS), UI_OUTLINE);

  for (size_t i = 0; i < SIZE(g_Dock); i++)
  {
    Rect item = GetDockItem(i);
    bool isHovered = (int)i == g_HoveredItem;
    const Window *window = GetDockWindow(i);

    if (g_Dock[i].StartsGroup)
    {
      GFX_FillRect((Rect){item.X - (DOCK_GAP + DOCK_SEPARATOR) / 2, item.Y + 8, 1, ICON_SIZE - 16}, 0x30FFFFFF);
    }
    ICON_Draw(g_Dock[i].Icon, item.X, isHovered ? item.Y - 4 : item.Y);
    if (window != NULL && window->IsOpen)
    {
      GFX_FillCircle(item.X + ICON_SIZE / 2, item.Y + ICON_SIZE + 5, 2, UI_STRONG);
    }

    if (isHovered && !(window != NULL && WINDOW_IsFocused(window) && window->IsPopup))
    {
      int width = FONT_GetTextWidth(FONT_BOLD, g_Dock[i].Label) + 28;
      Rect tooltip = {item.X + (ICON_SIZE - width) / 2, dock.Y - TOOLTIP_HEIGHT - 8, width, TOOLTIP_HEIGHT};
      GFX_DrawGlass(tooltip, CORNERS_All(TOOLTIP_HEIGHT / 2), UI_GLASS_BOTTOM, UI_GLASS_BOTTOM);
      GFX_DrawOutline(tooltip, CORNERS_All(TOOLTIP_HEIGHT / 2), UI_OUTLINE);
      GFX_DrawTextCentered(tooltip, FONT_BOLD, UI_STRONG, g_Dock[i].Label);
    }
  }
}

// ---- Mouse cursor ----

// An arrow with round corners, in subpixels: the border and the inside
static const int16_t g_CursorBorder[][2] = {{0, 8}, {10, 0}, {24, 2}, {262, 124}, {270, 138}, {262, 154}, {160, 186}, {110, 280}, {96, 288}, {80, 280}, {2, 26}};
static const int16_t g_CursorInside[][2] = {{28, 30}, {236, 138}, {144, 168}, {95, 254}};
#define CURSOR_SIZE 20

static Rect GetCursorRect(void)
{
  return (Rect){g_MouseX - 1, g_MouseY - 1, CURSOR_SIZE, CURSOR_SIZE};
}

static void DrawCursor(Rect dirty)
{
  if (g_HasMouse && !RECT_IsEmpty(RECT_Intersect(GetCursorRect(), dirty)))
  {
    int x = g_MouseX * GFX_SUBPIXELS;
    int y = g_MouseY * GFX_SUBPIXELS;
    GFX_FillPolygon(g_CursorBorder, SIZE(g_CursorBorder), x, y, 0xF0101114);
    GFX_FillPolygon(g_CursorInside, SIZE(g_CursorInside), x, y, 0xFFFFFFFF);
  }
}

// ---- Drawing ----

static void CopyToScreen(Rect rect)
{
  const FramebufferInfo *info = FRAMEBUFFER_GetInfo();
  bool isSameFormat = info->RedPosition == 16 && info->GreenPosition == 8 && info->BluePosition == 0;

  for (int y = rect.Y; y < rect.Y + rect.Height; y++)
  {
    const uint32_t *source = &g_Pixels[y * g_Width];
    volatile uint32_t *line = FRAMEBUFFER_GetLine(y);

    if (isSameFormat)
    {
      memcpy((void *)&line[rect.X], &source[rect.X], rect.Width * sizeof(uint32_t));
      continue;
    }
    for (int x = rect.X; x < rect.X + rect.Width; x++)
    {
      line[x] = FRAMEBUFFER_MapColor(source[x] >> 16, source[x] >> 8, source[x]);
    }
  }
}

static void DrawDirtyAreas(void)
{
  for (int i = 0; i < g_DirtyCount; i++)
  {
    Rect dirty = g_Dirty[i];
    GFX_SetClip(dirty);
    GFX_DrawBackground();
    WIDGETS_Draw(g_Width);
    for (int j = 0; j < g_WindowCount; j++)
    {
      if (IsVisible(g_Windows[j]))
      {
        DrawWindow(g_Windows[j], dirty);
      }
    }
    DrawDock(dirty);
    DrawCursor(dirty);
    CopyToScreen(dirty);
  }
  g_DirtyCount = 0;
}

// ---- Input ----

static void PressWindow(Window *window)
{
  Rect content = WINDOW_GetContent(window);
  Rect sidebar = WINDOW_GetSidebar(window);

  for (int i = 0; i < GetButtonCount(window); i++)
  {
    if (RECT_Contains(RECT_Grow(GetButton(window, i), BUTTON_GAP / 2), g_MouseX, g_MouseY))
    {
      g_Buttons[i].Action(window);
      return;
    }
  }

  if (g_MouseY < content.Y)
  {
    if (!window->IsMaximized)
    {
      g_Dragged = window;
      g_DragX = g_MouseX - window->Frame.X;
      g_DragY = g_MouseY - window->Frame.Y;
    }
  }
  else if (RECT_Contains(content, g_MouseX, g_MouseY) && window->OnClick != NULL)
  {
    window->OnClick(window, g_MouseX - content.X, g_MouseY - content.Y);
  }
  else if (RECT_Contains(sidebar, g_MouseX, g_MouseY) && window->OnSidebarClick != NULL)
  {
    window->OnSidebarClick(window, g_MouseX - sidebar.X, g_MouseY - sidebar.Y);
  }
}

static void HandlePress(void)
{
  int item = FindDockItem(g_MouseX, g_MouseY);
  if (item >= 0)
  {
    Window *window = GetDockWindow(item);
    if (window == NULL)
    {
      PROGRAM_Launch(g_Dock[item].Program, NULL);
    }
    else if (!WINDOW_IsFocused(window))
    {
      WINDOW_Open(window);
    }
    else if (window->IsPopup)
    {
      WINDOW_Close(window);
    }
    else
    {
      Minimize(window);
    }
    return;
  }

  for (int i = g_WindowCount - 1; i >= 0; i--)
  {
    Window *window = g_Windows[i];
    if (IsVisible(window) && RECT_Contains(window->Frame, g_MouseX, g_MouseY))
    {
      WINDOW_Open(window); // in front of the others
      PressWindow(window);
      return;
    }
  }

  // nothing: popups close
  Window *focused = GetFocused();
  if (focused != NULL && focused->IsPopup)
  {
    WINDOW_Close(focused);
  }
}

static void MoveMouse(int deltaX, int deltaY)
{
  Invalidate(GetCursorRect());
  g_MouseX = max(min(g_MouseX + deltaX, g_Width - 1), 0);
  g_MouseY = max(min(g_MouseY + deltaY, g_Height - 1), 0);
  Invalidate(GetCursorRect());

  if (g_Dragged != NULL)
  {
    InvalidateFrame(g_Dragged);
    g_Dragged->Frame.X = g_MouseX - g_DragX;
    g_Dragged->Frame.Y = max(g_MouseY - g_DragY, 0); // the title must stay visible
    InvalidateFrame(g_Dragged);
  }

  int hovered = FindDockItem(g_MouseX, g_MouseY);
  if (hovered != g_HoveredItem)
  {
    g_HoveredItem = hovered;
    InvalidateDock();
  }
}

static void HandleMouse(MouseEvent event)
{
  if (event.DeltaX != 0 || event.DeltaY != 0)
  {
    MoveMouse(event.DeltaX, event.DeltaY);
  }
  if (event.LeftButton && !g_IsButtonDown)
  {
    HandlePress();
  }
  if (!event.LeftButton)
  {
    g_Dragged = NULL;
  }
  g_IsButtonDown = event.LeftButton;

  Window *focused = GetFocused();
  if (event.Wheel != 0 && focused != NULL && focused->OnWheel != NULL)
  {
    focused->OnWheel(focused, event.Wheel);
  }
}

static void HandleInput(void)
{
  if (PROGRAM_IsStarting())
  {
    return; // what is written now is for its window
  }

  MouseEvent event;
  while (MOUSE_TryRead(&event))
  {
    if (!g_IsPaused)
    {
      HandleMouse(event);
    }
  }

  int key;
  while ((key = KEYBOARD_TryReadDesktopKey()) != KEY_NONE)
  {
    Window *focused = GetFocused();
    if (g_IsPaused)
    {
      KEYBOARD_SendToConsole(key);
    }
    else if (focused != NULL && focused->OnKey != NULL)
    {
      focused->OnKey(focused, key);
    }
  }
}

static void UpdateFocus(void)
{
  Window *focused = GetFocused();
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

static void LoadWallpaper(void)
{
  WALLPAPER_Load(g_Wallpaper, g_Background, g_Blurred, g_Width, g_Height);
  GFX_Initialize(g_Pixels, g_Background, g_Blurred, g_Width, g_Height);
}

static void Tick(void)
{
  Invalidate(WIDGETS_Update(g_Width));
  for (int i = 0; i < g_WindowCount; i++)
  {
    if (g_Windows[i]->IsOpen && g_Windows[i]->OnTick != NULL)
    {
      g_Windows[i]->OnTick(g_Windows[i]);
    }
  }
}

static void Run(void)
{
  uint64_t nextTick = 0;

  for (;;)
  {
    HandleInput();
    UpdateFocus();

    if (g_IsNewWallpaper)
    {
      g_IsNewWallpaper = false;
      LoadWallpaper();
      InvalidateAll();
    }

    if (PIT_GetMilliseconds() >= nextTick)
    {
      nextTick = PIT_GetMilliseconds() + TICK_INTERVAL;
      Tick();
    }
    TERMINAL_InvalidateChanges();
    if (!g_IsPaused)
    {
      DrawDirtyAreas();
    }
    THREAD_Wait();
  }
}

// ---- Interface for the rest of the system ----

static void LoadConfig(void)
{
  FAT_File file;
  char path[FS_MAX_PATH];
  if (FS_Open(CONFIG_PATH, &file) && file.Size < sizeof(path) && FAT_Read(&file, file.Size, path) == file.Size)
  {
    path[file.Size] = '\0';
    if (path[0] == '/')
    {
      strcpy(g_Wallpaper, path);
    }
  }
}

// They are placed for the biggest screen
static void PlaceWindows(void)
{
  for (int i = 0; i < g_WindowCount; i++)
  {
    PlaceWindow(g_Windows[i]);
  }
}

bool DESKTOP_Start(void)
{
  const FramebufferInfo *info = FRAMEBUFFER_GetInfo();
  if (info == NULL || info->Width < MIN_WIDTH || info->Height < MIN_HEIGHT)
  {
    return false;
  }

  g_Width = info->Width;
  g_Height = info->Height;
  size_t size = g_Width * g_Height * sizeof(uint32_t);
  HeapStats heap = HEAP_GetStats();
  if (heap.Total - heap.Used < 3 * size + MEMORY_FOR_PROGRAMS)
  {
    return false;
  }

  g_Pixels = kmalloc(size);
  g_Background = kmalloc(size);
  g_Blurred = kmalloc(size);
  if (g_Pixels == NULL || g_Background == NULL || g_Blurred == NULL ||
      !THREAD_Create(Run, THREAD_STACK_SIZE, NULL))
  {
    kfree(g_Pixels);
    kfree(g_Background);
    kfree(g_Blurred);
    return false;
  }

  LoadConfig();
  LoadWallpaper();
  PlaceWindows();

  g_HasMouse = MOUSE_Initialize();
  g_MouseX = g_Width / 2;
  g_MouseY = g_Height - DOCK_HEIGHT - 40;
  WIDGETS_Update(g_Width);
  InvalidateAll();

  CONSOLE_SetDriver(TERMINAL_GetConsoleDriver());
  KEYBOARD_SetDesktop(true);
  g_TerminalWindow.IsOpen = true;
  g_IsRunning = true;
  return true;
}

bool DESKTOP_IsRunning(void)
{
  return g_IsRunning;
}

void DESKTOP_SetPaused(bool paused)
{
  g_IsPaused = paused;
  if (g_IsRunning && !paused)
  {
    InvalidateAll();
  }
}

const char *DESKTOP_GetWallpaper(void)
{
  return g_Wallpaper;
}

void DESKTOP_SetWallpaper(const char *path)
{
  strcpy(g_Wallpaper, path);
  g_IsNewWallpaper = true;
  FS_WriteFile(CONFIG_PATH, path, strlen(path)); // if it fails, it is only forgotten
}

void DESKTOP_OpenPath(const char *path)
{
  FAT_File file;
  if (FS_Open(path, &file) && file.IsDirectory)
  {
    FILES_OpenDirectoryWindow(path);
  }
  else if (IMAGE_IsSupported(path))
  {
    PICTURES_OpenFile(path);
  }
  else
  {
    PROGRAM_Launch(NOTES_PATH, path);
  }
}

void DESKTOP_PrepareShutdown(void)
{
  if (g_IsRunning)
  {
    PROGRAM_CloseAll();
  }
}
