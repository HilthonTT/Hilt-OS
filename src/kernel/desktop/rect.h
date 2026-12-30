#pragma once

#include <stdbool.h>

typedef struct
{
  int X, Y, Width, Height;
} Rect;

bool RECT_Contains(Rect rect, int x, int y);
bool RECT_IsEmpty(Rect rect);
Rect RECT_Intersect(Rect a, Rect b);
Rect RECT_Union(Rect a, Rect b);
Rect RECT_Grow(Rect rect, int amount); // in all directions
