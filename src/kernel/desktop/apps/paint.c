#include "../controls.h"
#include "../desktop.h"
#include "../image.h"
#include "../wallpaper.h"
#include "apps.h"
#include <core/arrays.h>
#include <core/minmax.h>
#include <drivers/keyboard.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <stddef.h>

// Draws with the mouse. Drawings are saved in the directory of the pictures; also when the
// window is closed, so nothing is lost.

#define CANVAS_WIDTH 640
#define CANVAS_HEIGHT 440
#define PADDING 16
#define TOOLS_WIDTH 76
#define CANVAS_X (PADDING + TOOLS_WIDTH + PADDING)
#define WIDTH (CANVAS_X + CANVAS_WIDTH + PADDING)
#define HEIGHT (CANVAS_HEIGHT + 2 * PADDING)
#define SWATCH_SIZE 30
#define SWATCH_STEP 36
#define PAPER 0xFFFFFF

static const uint32_t g_Colors[] = {
    0x111113, 0x55555C, 0x9A9AA3, 0xFFFFFF, 0xD94A42, 0xE8913A, 0xEFCB45, 0x55A860, 0x3E86CF, 0x8A5CC4};
static const uint8_t g_Sizes[] = {2, 5, 12};

static uint32_t *g_Canvas = NULL;
static int g_Color = 0, g_Size = 1;
static int g_LastX, g_LastY;
static bool g_IsDrawing = false; // did the click start on the canvas?
static bool g_IsModified = false;

static void Draw(Window *window, Rect content);
static void OnOpen(Window *window);
static void OnClick(Window *window, int x, int y);
static void OnDrag(Window *window, int x, int y);
static void OnKey(Window *window, int key);
static bool OnClose(Window *window);

Window g_PaintWindow = {
    .Title = "Paint",
    .Frame = {0, 0, WIDTH, HEIGHT + WINDOW_HEADER_HEIGHT},
    .Draw = Draw,
    .OnOpen = OnOpen,
    .OnClick = OnClick,
    .OnDrag = OnDrag,
    .OnKey = OnKey,
    .OnClose = OnClose,
};

// ---- Canvas ----

static void Clear(void)
{
  for (int i = 0; g_Canvas != NULL && i < CANVAS_WIDTH * CANVAS_HEIGHT; i++)
  {
    g_Canvas[i] = PAPER;
  }
  g_IsModified = false;
  WINDOW_Invalidate(&g_PaintWindow);
}

static void OnOpen(Window *window)
{
  (void)window;
  g_Canvas = kmalloc(CANVAS_WIDTH * CANVAS_HEIGHT * sizeof(uint32_t));
  Clear();
}

static bool Save(void)
{
  char path[FS_MAX_PATH];
  if (!g_IsModified)
  {
    return true;
  }
  const char *error = IMAGE_SaveNew(WALLPAPER_DIRECTORY, "paint", g_Canvas, CANVAS_WIDTH, CANVAS_HEIGHT, path);
  DESKTOP_Notify((error == NULL) ? "Drawing saved" : "The drawing can't be saved", (error == NULL) ? path : error);
  g_IsModified = error != NULL;
  return error == NULL;
}

static bool OnClose(Window *window)
{
  (void)window;
  if (!Save())
  {
    return false; // there is a message
  }
  kfree(g_Canvas);
  g_Canvas = NULL;
  return true;
}

static void Stamp(int centerX, int centerY)
{
  int radius = g_Sizes[g_Size];
  for (int y = max(centerY - radius, 0); y <= min(centerY + radius, CANVAS_HEIGHT - 1); y++)
  {
    for (int x = max(centerX - radius, 0); x <= min(centerX + radius, CANVAS_WIDTH - 1); x++)
    {
      int dx = x - centerX, dy = y - centerY;
      if (dx * dx + dy * dy <= radius * radius)
      {
        g_Canvas[y * CANVAS_WIDTH + x] = g_Colors[g_Color];
      }
    }
  }
}

// Positions are relative to the canvas, and can be outside of it
static void DrawTo(int x, int y)
{
  x = max(min(x, CANVAS_WIDTH + 50), -50);
  y = max(min(y, CANVAS_HEIGHT + 50), -50);

  int dx = x - g_LastX, dy = y - g_LastY;
  int steps = max(max(max(dx, -dx), max(dy, -dy)), 1);
  for (int i = 0; i <= steps; i++)
  {
    Stamp(g_LastX + dx * i / steps, g_LastY + dy * i / steps);
  }

  int radius = g_Sizes[g_Size] + 1;
  Rect changed = {CANVAS_X + min(x, g_LastX), PADDING + min(y, g_LastY), max(dx, -dx) + 1, max(dy, -dy) + 1};
  WINDOW_InvalidatePart(&g_PaintWindow, RECT_Grow(changed, radius));
  g_LastX = x;
  g_LastY = y;
  g_IsModified = true;
}

// ---- Tools ----

static Rect GetSwatch(int index)
{
  return (Rect){PADDING + 4 + index % 2 * SWATCH_STEP, PADDING + index / 2 * SWATCH_STEP, SWATCH_SIZE, SWATCH_SIZE};
}

static Rect GetSizeButton(int index)
{
  return (Rect){PADDING + index * 26, PADDING + 5 * SWATCH_STEP + 14, 24, 34};
}

static Rect GetButton(int index) // clear and save
{
  return (Rect){PADDING, HEIGHT - PADDING - 34 - (1 - index) * 42, TOOLS_WIDTH, 34};
}

static void Draw(Window *window, Rect content)
{
  (void)window;
  for (int i = 0; i < (int)SIZE(g_Colors); i++)
  {
    Rect swatch = CONTROL_Place(content, GetSwatch(i));
    if (i == g_Color)
    {
      GFX_FillRounded(RECT_Grow(swatch, 3), CONTROL_RADIUS + 3, UI_ACCENT);
      GFX_FillRounded(RECT_Grow(swatch, 1), CONTROL_RADIUS + 1, UI_PLATE);
    }
    GFX_FillRounded(swatch, CONTROL_RADIUS, 0xFF000000 | g_Colors[i]);
    GFX_DrawOutline(swatch, CORNERS_All(CONTROL_RADIUS), 0x50808080);
  }
  for (int i = 0; i < (int)SIZE(g_Sizes); i++)
  {
    Rect button = CONTROL_Place(content, GetSizeButton(i));
    if (i == g_Size)
    {
      GFX_FillRounded(button, CONTROL_RADIUS, UI_CARD_ACTIVE);
    }
    GFX_FillCircle(button.X + button.Width / 2, button.Y + button.Height / 2, 2 + 3 * i, UI_STRONG);
  }
  CONTROL_DrawButton(CONTROL_Place(content, GetButton(0)), BUTTON_NORMAL, "Clear");
  CONTROL_DrawButton(CONTROL_Place(content, GetButton(1)), BUTTON_PRIMARY, "Save");

  Rect canvas = {content.X + CANVAS_X, content.Y + PADDING, CANVAS_WIDTH, CANVAS_HEIGHT};
  if (g_Canvas != NULL)
  {
    GFX_DrawImage(canvas, 3, g_Canvas, CANVAS_WIDTH, CANVAS_HEIGHT);
    GFX_DrawOutline(canvas, CORNERS_All(3), 0x50808080);
  }
  else
  {
    GFX_DrawTextCentered(canvas, FONT_NORMAL, UI_MUTED, "There isn't enough memory to draw.");
  }
}

// ---- Input ----

static void OnClick(Window *window, int x, int y)
{
  Rect canvas = {CANVAS_X, PADDING, CANVAS_WIDTH, CANVAS_HEIGHT};
  g_IsDrawing = g_Canvas != NULL && RECT_Contains(canvas, x, y);
  if (g_IsDrawing)
  {
    g_LastX = x - CANVAS_X;
    g_LastY = y - PADDING;
    DrawTo(g_LastX, g_LastY);
    return;
  }

  for (int i = 0; i < (int)SIZE(g_Colors); i++)
  {
    g_Color = RECT_Contains(GetSwatch(i), x, y) ? i : g_Color;
  }
  for (int i = 0; i < (int)SIZE(g_Sizes); i++)
  {
    g_Size = RECT_Contains(GetSizeButton(i), x, y) ? i : g_Size;
  }
  if (RECT_Contains(GetButton(0), x, y))
  {
    Clear();
  }
  else if (RECT_Contains(GetButton(1), x, y))
  {
    Save();
  }
  WINDOW_Invalidate(window);
}

static void OnDrag(Window *window, int x, int y)
{
  (void)window;
  if (g_IsDrawing)
  {
    DrawTo(x - CANVAS_X, y - PADDING);
  }
}

static void OnKey(Window *window, int key)
{
  (void)window;
  if (key == KEY_CTRL('s'))
  {
    Save();
  }
}
