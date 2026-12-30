#pragma once

#include <boot/bootparams.h>

// Switches to a graphics mode with a linear framebuffer. If there isn't a
// suitable one, the screen stays in text mode and framebufferOut->Address is 0.
void VIDEO_Initialize(FramebufferInfo *framebufferOut);
