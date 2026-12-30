#include "rect.h"
#include <core/minmax.h>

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
