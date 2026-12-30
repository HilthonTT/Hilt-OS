#pragma once

#include "console.h"

// The standard 80x25 text mode, used if there is no framebuffer
const ConsoleDriver *VGATEXT_GetDriver(void);
