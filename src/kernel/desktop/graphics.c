#include "graphics.h"
#include <core/memory.h>
#include <core/minmax.h>
#include <stddef.h>

#define OPAQUE 255

#define SUBPIXELS GFX_SUBPIXELS

static uint32_t *g_Pixels;
static const uint32_t *g_Background;
static const uint32_t *g_Blurred;
static int g_Width, g_Height;
static Rect g_Clip;

// ---- Rectangles ----

bool RECT_Contains(Rect rect, int x, int y)
{
  return x >= rect.X && y >= rect.Y && x < rect.X + rect.Width && y < rect.Y + rect.Height;
}

bool RECT_IsEmpty(Rect rect)
{
  return rect.Width <= 0 || rect.Height <= 0;
}

Rect RECT_Intersect(Rect a, Rect b)
{
  int left = max(a.X, b.X);
  int top = max(a.Y, b.Y);
  int right = min(a.X + a.Width, b.X + b.Width);
  int bottom = min(a.Y + a.Height, b.Y + b.Height);
  return (Rect){left, top, max(right - left, 0), max(bottom - top, 0)};
}

Rect RECT_Union(Rect a, Rect b)
{
  if (RECT_IsEmpty(a))
  {
    return b;
  }
  if (RECT_IsEmpty(b))
  {
    return a;
  }
  int left = min(a.X, b.X);
  int top = min(a.Y, b.Y);
  int right = max(a.X + a.Width, b.X + b.Width);
  int bottom = max(a.Y + a.Height, b.Y + b.Height);
  return (Rect){left, top, right - left, bottom - top};
}

Rect RECT_Grow(Rect rect, int amount)
{
  return (Rect){rect.X - amount, rect.Y - amount, rect.Width + 2 * amount, rect.Height + 2 * amount};
}

// ---- Pixels ----

void GFX_Initialize(uint32_t *pixels, const uint32_t *background, const uint32_t *blurred, int width, int height)
{
  g_Pixels = pixels;
  g_Background = background;
  g_Blurred = blurred;
  g_Width = width;
  g_Height = height;
  GFX_SetClip((Rect){0, 0, width, height});
}

void GFX_SetClip(Rect clip)
{
  g_Clip = RECT_Intersect(clip, (Rect){0, 0, g_Width, g_Height});
}

Rect GFX_GetClip(void)
{
  return g_Clip;
}

uint32_t GFX_SquareRoot(uint32_t value)
{
  uint32_t result = 0;
  for (uint32_t bit = 1u << 30; bit != 0; bit >>= 2)
  {
    if (value >= result + bit)
    {
      value -= result + bit;
      result = (result >> 1) + bit;
    }
    else
    {
      result >>= 1;
    }
  }
  return result;
}

// Alpha goes from 0 to 256, so there is no need to divide. Red and blue are calculated
// together: there is enough space between them.
static inline uint32_t Mix(uint32_t below, uint32_t above, uint32_t alpha)
{
  uint32_t redBlue = ((below & 0xFF00FF) * (256 - alpha) + (above & 0xFF00FF) * alpha) >> 8;
  uint32_t green = ((below & 0x00FF00) * (256 - alpha) + (above & 0x00FF00) * alpha) >> 8;
  return (redBlue & 0xFF00FF) | (green & 0x00FF00);
}

// From 0 - 255 to 0 - 256
static inline uint32_t ToAlpha(uint32_t value)
{
  return value + (value >> 7);
}

uint32_t GFX_MixColors(uint32_t from, uint32_t to, uint32_t position)
{
  uint32_t alpha = ToAlpha(position);
  uint32_t opacity = ((from >> 24) * (256 - alpha) + (to >> 24) * alpha) >> 8;
  return Mix(from, to, alpha) | (opacity << 24);
}

// ---- Shapes ----

// How much of a pixel is inside of a circle, from 0 to 255
static uint32_t GetCoverage(int distanceX, int distanceY, int radius)
{
  int distance = GFX_SquareRoot(distanceX * distanceX + distanceY * distanceY);
  int inside = radius + SUBPIXELS / 2 - distance;
  return max(min(inside, SUBPIXELS), 0) * OPAQUE / SUBPIXELS;
}

// How much of a pixel is inside of a rectangle with rounded corners
static uint32_t GetRoundedCoverage(Rect rect, Corners corners, int x, int y)
{
  // position relative to the closest corner
  int fromLeft = x - rect.X;
  int fromTop = y - rect.Y;
  int fromRight = rect.Width - 1 - fromLeft;
  int fromBottom = rect.Height - 1 - fromTop;
  int horizontal = min(fromLeft, fromRight);
  int vertical = min(fromTop, fromBottom);
  bool isLeft = fromLeft < fromRight;
  int radius = isLeft ? corners.TopLeft : corners.TopRight;
  if (fromTop >= radius)
  {
    vertical = fromBottom;
    radius = isLeft ? corners.BottomLeft : corners.BottomRight;
  }

  if (horizontal < 0 || min(fromTop, fromBottom) < 0)
  {
    return 0;
  }
  if (horizontal >= radius || vertical >= radius)
  {
    return OPAQUE;
  }
  return GetCoverage((radius - horizontal) * SUBPIXELS - SUBPIXELS / 2,
                     (radius - vertical) * SUBPIXELS - SUBPIXELS / 2, radius * SUBPIXELS);
}

static int GetBiggestRadius(Corners corners)
{
  return max(max(corners.TopLeft, corners.TopRight), max(corners.BottomLeft, corners.BottomRight));
}

// All the filled shapes: with a gradient from top to bottom, on glass or not
static void Fill(Rect rect, Corners corners, uint32_t top, uint32_t bottom, bool isGlass)
{
  Rect visible = RECT_Intersect(rect, g_Clip);
  int radius = GetBiggestRadius(corners);

  for (int y = visible.Y; y < visible.Y + visible.Height; y++)
  {
    uint32_t color = (top == bottom) ? top : GFX_MixColors(top, bottom, (y - rect.Y) * OPAQUE / rect.Height);
    uint32_t alpha = ToAlpha(color >> 24);
    uint32_t *line = &g_Pixels[y * g_Width];
    const uint32_t *blurredLine = &g_Blurred[y * g_Width];
    bool hasCorners = y < rect.Y + radius || y >= rect.Y + rect.Height - radius;

    for (int x = visible.X; x < visible.X + visible.Width; x++)
    {
      uint32_t coverage = OPAQUE;
      if (hasCorners && (x < rect.X + radius || x >= rect.X + rect.Width - radius))
      {
        coverage = GetRoundedCoverage(rect, corners, x, y);
      }

      if (isGlass)
      {
        uint32_t glass = Mix(blurredLine[x], color, alpha);
        line[x] = (coverage == OPAQUE) ? glass : Mix(line[x], glass, ToAlpha(coverage));
      }
      else
      {
        line[x] = Mix(line[x], color, (coverage == OPAQUE) ? alpha : alpha * ToAlpha(coverage) >> 8);
      }
    }
  }
}

void GFX_DrawBackground(void)
{
  for (int y = g_Clip.Y; y < g_Clip.Y + g_Clip.Height; y++)
  {
    int offset = y * g_Width + g_Clip.X;
    memcpy(&g_Pixels[offset], &g_Background[offset], g_Clip.Width * sizeof(uint32_t));
  }
}

void GFX_FillRect(Rect rect, uint32_t color)
{
  Fill(rect, CORNERS_All(0), color, color, false);
}

void GFX_FillRounded(Rect rect, int radius, uint32_t color)
{
  radius = min(radius, min(rect.Width, rect.Height) / 2);
  Fill(rect, CORNERS_All(radius), color, color, false);
}

void GFX_FillGradient(Rect rect, Corners corners, uint32_t top, uint32_t bottom)
{
  Fill(rect, corners, top, bottom, false);
}

void GFX_DrawGlass(Rect rect, Corners corners, uint32_t top, uint32_t bottom)
{
  Fill(rect, corners, top, bottom, true);
}

void GFX_FillCircle(int centerX, int centerY, int radius, uint32_t color)
{
  GFX_FillRounded((Rect){centerX - radius, centerY - radius, 2 * radius, 2 * radius}, radius, color);
}

static void BlendPixel(int x, int y, uint32_t color, uint32_t coverage)
{
  if (coverage > 0 && RECT_Contains(g_Clip, x, y))
  {
    uint32_t *pixel = &g_Pixels[y * g_Width + x];
    *pixel = Mix(*pixel, color, ToAlpha(color >> 24) * ToAlpha(coverage) >> 8);
  }
}

void GFX_DrawOutline(Rect rect, Corners corners, uint32_t color)
{
  Rect visible = RECT_Intersect(rect, g_Clip);
  Rect inner = RECT_Grow(rect, -1);
  Corners innerCorners = {max(corners.TopLeft - 1, 0), max(corners.TopRight - 1, 0),
                          max(corners.BottomLeft - 1, 0), max(corners.BottomRight - 1, 0)};
  int radius = max(GetBiggestRadius(corners), 1);

  for (int y = visible.Y; y < visible.Y + visible.Height; y++)
  {
    // as if there was a light above
    uint32_t position = (y - rect.Y) * OPAQUE / rect.Height;
    uint32_t alpha = (color >> 24) * (384 - position) >> 8;
    uint32_t lineColor = (color & 0xFFFFFF) | (min(alpha, (uint32_t)OPAQUE) << 24);
    bool isBorder = y < rect.Y + radius || y >= rect.Y + rect.Height - radius;

    for (int x = visible.X; x < visible.X + visible.Width; x++)
    {
      if (!isBorder && x == rect.X + 1)
      {
        x = max(rect.X + rect.Width - 1, x); // nothing in the middle
        if (x >= visible.X + visible.Width)
        {
          break;
        }
      }
      // the difference between the shape and a smaller one
      uint32_t outside = GetRoundedCoverage(rect, corners, x, y);
      uint32_t inside = GetRoundedCoverage(inner, innerCorners, x, y);
      BlendPixel(x, y, lineColor, outside - min(inside, outside));
    }
  }
}

void GFX_DrawStroke(int x1, int y1, int x2, int y2, int thickness, uint32_t color)
{
  Rect bounds = {min(x1, x2) / SUBPIXELS, min(y1, y2) / SUBPIXELS, 0, 0};
  bounds.Width = max(x1, x2) / SUBPIXELS - bounds.X + 1;
  bounds.Height = max(y1, y2) / SUBPIXELS - bounds.Y + 1;
  Rect visible = RECT_Intersect(RECT_Grow(bounds, thickness / SUBPIXELS + 1), g_Clip);

  int dx = x2 - x1;
  int dy = y2 - y1;
  int lengthSquared = max(dx * dx + dy * dy, 1);

  for (int y = visible.Y; y < visible.Y + visible.Height; y++)
  {
    for (int x = visible.X; x < visible.X + visible.Width; x++)
    {
      // the closest point of the line, from 0 to 256
      int fromX = x * SUBPIXELS - x1;
      int fromY = y * SUBPIXELS - y1;
      int64_t product = (int64_t)(fromX * dx + fromY * dy) * 256;
      int along = max(min(product, (int64_t)lengthSquared * 256), 0) / lengthSquared;
      BlendPixel(x, y, color, GetCoverage(fromX - dx * along / 256, fromY - dy * along / 256, thickness / 2));
    }
  }
}

void GFX_DrawRing(int centerX, int centerY, int radius, int thickness, uint32_t color)
{
  Rect bounds = {centerX / SUBPIXELS, centerY / SUBPIXELS, 1, 1};
  Rect visible = RECT_Intersect(RECT_Grow(bounds, (radius + thickness) / SUBPIXELS + 1), g_Clip);

  for (int y = visible.Y; y < visible.Y + visible.Height; y++)
  {
    for (int x = visible.X; x < visible.X + visible.Width; x++)
    {
      int dx = x * SUBPIXELS - centerX;
      int dy = y * SUBPIXELS - centerY;
      int distance = (int)GFX_SquareRoot(dx * dx + dy * dy) - radius;
      BlendPixel(x, y, color, GetCoverage(distance, 0, thickness / 2));
    }
  }
}

static bool IsInPolygon(const int16_t (*points)[2], int count, int x, int y)
{
  bool isInside = false;
  for (int i = 0, j = count - 1; i < count; j = i++)
  {
    int x1 = points[i][0], y1 = points[i][1], x2 = points[j][0], y2 = points[j][1];
    if ((y1 > y) != (y2 > y) && x < (x2 - x1) * (y - y1) / (y2 - y1) + x1)
    {
      isInside = !isInside;
    }
  }
  return isInside;
}

void GFX_FillPolygon(const int16_t (*points)[2], int count, int x, int y, uint32_t color)
{
  int left = points[0][0], right = left, top = points[0][1], bottom = top;
  for (int i = 1; i < count; i++)
  {
    left = min(left, points[i][0]);
    right = max(right, points[i][0]);
    top = min(top, points[i][1]);
    bottom = max(bottom, points[i][1]);
  }

  Rect bounds = {(x + left) / SUBPIXELS, (y + top) / SUBPIXELS, (right - left) / SUBPIXELS + 1, (bottom - top) / SUBPIXELS + 1};
  Rect visible = RECT_Intersect(RECT_Grow(bounds, 1), g_Clip);
  for (int pixelY = visible.Y; pixelY < visible.Y + visible.Height; pixelY++)
  {
    for (int pixelX = visible.X; pixelX < visible.X + visible.Width; pixelX++)
    {
      int covered = 0;
      for (int i = 0; i < 16; i++) // points of the pixel
      {
        covered += IsInPolygon(points, count, pixelX * SUBPIXELS + i % 4 * 4 - 6 - x, pixelY * SUBPIXELS + i / 4 * 4 - 6 - y);
      }
      BlendPixel(pixelX, pixelY, color, covered * OPAQUE / 16);
    }
  }
}

void GFX_DrawImage(Rect rect, int radius, const uint32_t *pixels, int width, int height)
{
  Rect visible = RECT_Intersect(rect, g_Clip);

  // size of a pixel of the screen in the image, in 1/256
  int step = min(width * 256 / rect.Width, height * 256 / rect.Height);
  int startX = (width * 256 - rect.Width * step) / 2;
  int startY = (height * 256 - rect.Height * step) / 2;

  for (int y = visible.Y; y < visible.Y + visible.Height; y++)
  {
    int sourceY = startY + (y - rect.Y) * step;
    const uint32_t *line = &pixels[min(sourceY >> 8, height - 1) * width];
    const uint32_t *nextLine = &pixels[min((sourceY >> 8) + 1, height - 1) * width];
    for (int x = visible.X; x < visible.X + visible.Width; x++)
    {
      int sourceX = startX + (x - rect.X) * step;
      int column = min(sourceX >> 8, width - 1);
      int nextColumn = min(column + 1, width - 1);
      uint32_t above = Mix(line[column], line[nextColumn], sourceX & 0xFF);
      uint32_t below = Mix(nextLine[column], nextLine[nextColumn], sourceX & 0xFF);
      BlendPixel(x, y, 0xFF000000 | Mix(above, below, sourceY & 0xFF), GetRoundedCoverage(rect, CORNERS_All(radius), x, y));
    }
  }
}

void GFX_DrawShadow(Rect rect, int radius, int size, uint8_t alpha)
{
  Rect visible = RECT_Intersect(RECT_Grow(rect, size), g_Clip);

  // the part under the window can't be seen, except at the corners
  int innerLeft = rect.X + radius;
  int innerRight = rect.X + rect.Width - radius;
  int innerTop = rect.Y + radius;
  int innerBottom = rect.Y + rect.Height - radius;

  for (int y = visible.Y; y < visible.Y + visible.Height; y++)
  {
    uint32_t *line = &g_Pixels[y * g_Width];
    int distanceY = max(max(innerTop - y, y - innerBottom + 1), 0);

    for (int x = visible.X; x < visible.X + visible.Width; x++)
    {
      if (distanceY < radius && x >= rect.X && x < rect.X + rect.Width &&
          (distanceY == 0 || (x >= innerLeft && x < innerRight)))
      {
        x = (distanceY == 0) ? rect.X + rect.Width - 1 : innerRight - 1; // skip it
        continue;
      }

      int distanceX = max(max(innerLeft - x, x - innerRight + 1), 0);
      int distance = (distanceX == 0) ? distanceY : (distanceY == 0) ? distanceX : (int)GFX_SquareRoot(distanceX * distanceX + distanceY * distanceY);
      int strength = max(size - max(distance - radius, 0), 0);
      line[x] = Mix(line[x], 0, alpha * strength / size * strength / size);
    }
  }
}

// ---- Text ----

static void DrawGlyph(int x, int y, const Glyph *glyph, uint32_t color)
{
  Rect rect = {x, y, glyph->Width, glyph->Height};
  Rect visible = RECT_Intersect(rect, g_Clip);
  const uint8_t *pixels = FONT_GetPixels(glyph);
  uint32_t alpha = ToAlpha(color >> 24);

  for (int pixelY = visible.Y; pixelY < visible.Y + visible.Height; pixelY++)
  {
    const uint8_t *source = &pixels[(pixelY - y) * glyph->Width - x];
    uint32_t *line = &g_Pixels[pixelY * g_Width];
    for (int pixelX = visible.X; pixelX < visible.X + visible.Width; pixelX++)
    {
      if (source[pixelX] != 0)
      {
        line[pixelX] = Mix(line[pixelX], color, alpha * ToAlpha(source[pixelX]) >> 8);
      }
    }
  }
}

int GFX_DrawText(int x, int y, FontId font, uint32_t color, const char *text)
{
  int baseline = y + FONT_GetAscent(font);
  int position = x * 64 + 32;
  for (; *text; text++)
  {
    const Glyph *glyph = FONT_GetGlyph(font, *text);
    DrawGlyph((position >> 6) + glyph->Left, baseline - glyph->Top, glyph, color);
    position += glyph->Advance;
  }
  return position >> 6;
}

void GFX_DrawTextCentered(Rect rect, FontId font, uint32_t color, const char *text)
{
  GFX_DrawText(rect.X + (rect.Width - FONT_GetTextWidth(font, text)) / 2,
               rect.Y + (rect.Height - FONT_GetLineHeight(font)) / 2, font, color, text);
}

void GFX_DrawTextRight(int right, int y, FontId font, uint32_t color, const char *text)
{
  GFX_DrawText(right - FONT_GetTextWidth(font, text), y, font, color, text);
}

void GFX_DrawTextLimited(int x, int y, int width, FontId font, uint32_t color, const char *text)
{
  static const char ellipsis[] = "...";
  int limit = x + width;

  if (FONT_GetTextWidth(font, text) <= width)
  {
    GFX_DrawText(x, y, font, color, text);
    return;
  }

  limit -= FONT_GetTextWidth(font, ellipsis);
  for (; *text && x + (FONT_GetGlyph(font, *text)->Advance >> 6) < limit; text++)
  {
    char character[2] = {*text, '\0'};
    x = GFX_DrawText(x, y, font, color, character);
  }
  GFX_DrawText(x, y, font, color, ellipsis);
}

void GFX_DrawTerminalGlyph(int x, int y, const uint8_t *glyph, uint32_t color)
{
  Rect visible = RECT_Intersect((Rect){x, y, 8, 16}, g_Clip);
  for (int pixelY = visible.Y; pixelY < visible.Y + visible.Height; pixelY++)
  {
    uint8_t bits = glyph[pixelY - y];
    for (int pixelX = visible.X; bits != 0 && pixelX < visible.X + visible.Width; pixelX++)
    {
      if (bits & (0x80 >> (pixelX - x)))
      {
        g_Pixels[pixelY * g_Width + pixelX] = color;
      }
    }
  }
}
