#pragma once

#include "console.h"
#include <boot/bootparams.h>

// Graphics mode, set up by the bootloader

void FRAMEBUFFER_Initialize(const FramebufferInfo *info);

// NULL if the screen is in text mode
const FramebufferInfo *FRAMEBUFFER_GetInfo(void);
const ConsoleDriver *FRAMEBUFFER_GetDriver(void);

// Converts a color to the pixel format of the screen
uint32_t FRAMEBUFFER_MapColor(uint8_t red, uint8_t green, uint8_t blue);

// Pixels of a line; they should only be written to
volatile uint32_t *FRAMEBUFFER_GetLine(int y);

// The lines of a character of the font of the BIOS, 8x16 pixels. The leftmost pixel is
// the most significant bit.
const uint8_t *FRAMEBUFFER_GetGlyph(char c);
