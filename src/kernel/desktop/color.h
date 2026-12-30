#pragma once

#include <stdint.h>

// Calculations with colors: 0xAARRGGBB

// Alpha goes from 0 to 256, so there is no need to divide. Red and blue are calculated
// together: there is enough space between them. The result has no alpha.
static inline uint32_t COLOR_Blend(uint32_t below, uint32_t above, uint32_t alpha)
{
  uint32_t redBlue = ((below & 0xFF00FF) * (256 - alpha) + (above & 0xFF00FF) * alpha) >> 8;
  uint32_t green = ((below & 0x00FF00) * (256 - alpha) + (above & 0x00FF00) * alpha) >> 8;
  return (redBlue & 0xFF00FF) | (green & 0x00FF00);
}

// From 0 - 255 to 0 - 256
static inline uint32_t COLOR_ToAlpha(uint32_t value)
{
  return value + (value >> 7);
}

// Between two colors; the position goes from 0 to 255
static inline uint32_t COLOR_Mix(uint32_t from, uint32_t to, uint32_t position)
{
  uint32_t alpha = COLOR_ToAlpha(position);
  uint32_t opacity = ((from >> 24) * (256 - alpha) + (to >> 24) * alpha) >> 8;
  return COLOR_Blend(from, to, alpha) | (opacity << 24);
}
