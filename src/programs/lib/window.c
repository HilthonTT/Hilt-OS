#include "window.h"
#include "hilt.h"

// The functions of the desktop, for programs: they only make a list, which the kernel
// draws. If it gets too long, the rest isn't visible.

static WindowShape g_Shapes[WINDOW_MAX_SHAPES];
static uint32_t g_ShapeCount = 0;
static char g_Texts[WINDOW_MAX_TEXTS];
static uint32_t g_TextsSize = 0;

// ---- Windows ----

Style g_Style; // the same as in the kernel

static void UpdateStyle(void)
{
  SystemCall(SYSCALL_GET_STYLE, (uint32_t)&g_Style, 0, 0, 0);
}

bool CreateWindow(const WindowOptions *options)
{
  UpdateStyle();
  return SystemCall(SYSCALL_CREATE_WINDOW, (uint32_t)options, 0, 0, 0) == 0;
}

void SetWindowHeading(const char *heading)
{
  SystemCall(SYSCALL_SET_HEADING, (uint32_t)heading, 0, 0, 0);
}

void ShowWindow(void)
{
  WindowContents contents = {g_Shapes, g_ShapeCount, g_Texts, g_TextsSize};
  SystemCall(SYSCALL_SHOW_WINDOW, (uint32_t)&contents, 0, 0, 0);
  g_ShapeCount = 0;
  g_TextsSize = 0;
}

bool ReadEvent(WindowEvent *eventOut, uint32_t milliseconds)
{
  if (SystemCall(SYSCALL_READ_EVENT, (uint32_t)eventOut, milliseconds, 0, 0) != 1)
  {
    return false;
  }
  if (eventOut->Kind == EVENT_STYLE)
  {
    UpdateStyle();
  }
  return true;
}

Rect GetSidebar(int width, int height)
{
  return (Rect){-width - WINDOW_GAP, 0, width, height};
}

// ---- Shapes ----

static void AddShape(WindowShape shape, Rect rect)
{
  if (g_ShapeCount < WINDOW_MAX_SHAPES)
  {
    shape.X = rect.X;
    shape.Y = rect.Y;
    shape.Width = rect.Width;
    shape.Height = rect.Height;
    g_Shapes[g_ShapeCount++] = shape;
  }
}

static void AddText(ShapeKind kind, Rect rect, FontId font, uint32_t color, const char *text)
{
  uint32_t size = strlen(text) + 1;
  if (size <= WINDOW_MAX_TEXTS - g_TextsSize)
  {
    AddShape((WindowShape){.Kind = kind, .Style = font, .Color = color, .Text = g_TextsSize}, rect);
    memcpy(&g_Texts[g_TextsSize], text, size);
    g_TextsSize += size;
  }
}

void GFX_FillGradient(Rect rect, Corners corners, uint32_t top, uint32_t bottom)
{
  AddShape((WindowShape){.Kind = SHAPE_FILL,
                         .Corners = {corners.TopLeft, corners.TopRight, corners.BottomLeft, corners.BottomRight},
                         .Color = top,
                         .BottomColor = bottom},
           rect);
}

void GFX_FillRounded(Rect rect, int radius, uint32_t color)
{
  GFX_FillGradient(rect, CORNERS_All(min(radius, min(rect.Width, rect.Height) / 2)), color, color);
}

void GFX_FillRect(Rect rect, uint32_t color)
{
  GFX_FillRounded(rect, 0, color);
}

void GFX_FillCircle(int centerX, int centerY, int radius, uint32_t color)
{
  GFX_FillRounded((Rect){centerX - radius, centerY - radius, 2 * radius, 2 * radius}, radius, color);
}

void GFX_DrawOutline(Rect rect, Corners corners, uint32_t color)
{
  AddShape((WindowShape){.Kind = SHAPE_OUTLINE,
                         .Corners = {corners.TopLeft, corners.TopRight, corners.BottomLeft, corners.BottomRight},
                         .Color = color},
           rect);
}

int GFX_DrawText(int x, int y, FontId font, uint32_t color, const char *text)
{
  AddText(SHAPE_TEXT, (Rect){x, y, 0, 0}, font, color, text);
  return x + FONT_GetTextWidth(font, text);
}

void GFX_DrawTextLimited(int x, int y, int width, FontId font, uint32_t color, const char *text)
{
  AddText(SHAPE_TEXT_LIMITED, (Rect){x, y, width, 0}, font, color, text);
}

void GFX_DrawTextRight(int right, int y, FontId font, uint32_t color, const char *text)
{
  AddText(SHAPE_TEXT_RIGHT, (Rect){right, y, 0, 0}, font, color, text);
}

void GFX_DrawTextCentered(Rect rect, FontId font, uint32_t color, const char *text)
{
  AddText(SHAPE_TEXT_CENTERED, rect, font, color, text);
}

void SYMBOL_Draw(SymbolId symbol, int x, int y, uint32_t color)
{
  AddShape((WindowShape){.Kind = SHAPE_SYMBOL, .Style = symbol, .Color = color}, (Rect){x, y, 0, 0});
}

// ---- Clip rectangle ----

static Rect g_Clip = {-8192, -8192, 16384, 16384}; // everything

void GFX_SetClip(Rect clip)
{
  g_Clip = clip;
  AddShape((WindowShape){.Kind = SHAPE_CLIP}, clip);
}

Rect GFX_GetClip(void)
{
  return g_Clip;
}

// ---- Fonts ----

int FONT_GetTextWidth(FontId font, const char *text)
{
  return ((SystemCall(SYSCALL_MEASURE_TEXT, font, (uint32_t)text, 0, 0) & 0xFFFFFF) + 32) >> 6;
}

int FONT_GetLineHeight(FontId font)
{
  return (uint32_t)SystemCall(SYSCALL_MEASURE_TEXT, font, (uint32_t)"", 0, 0) >> 24;
}
