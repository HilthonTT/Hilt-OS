#pragma once

#include "graphics.h"

// The clock, the calendar and the other things which are always on the desktop. The
// width is the one of the screen.

void WIDGETS_Draw(int screenWidth);

// Returns the area which has to be drawn again, which can be empty. Call it every second.
Rect WIDGETS_Update(int screenWidth);
