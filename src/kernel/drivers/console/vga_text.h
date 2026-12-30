#pragma once

#include "console.h"

// The standard 80x25 text mode, used if there is no framebuffer
void VGATEXT_Initialize(void);
const ConsoleDriver *VGATEXT_GetDriver(void);
