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
