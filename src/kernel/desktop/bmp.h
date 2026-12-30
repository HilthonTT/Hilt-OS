#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// BMP images without compression: screenshots and drawings are saved like this. Pixels
// are 0xRRGGBB.

size_t BMP_GetFileSize(int width, int height); // of what BMP_Encode writes
void BMP_Encode(const uint32_t *pixels, int width, int height, uint8_t *fileOut);

// The file can have any contents. False if it's not an image that we can read: only 24 and
// 32 bits per pixel are supported.
bool BMP_GetSize(const uint8_t *file, size_t size, int *widthOut, int *heightOut);

// Only takes one of every "step" pixels, in both directions. The output has
// BMP_Reduce(width, step) * BMP_Reduce(height, step) pixels. Call BMP_GetSize before.
void BMP_Decode(const uint8_t *file, int step, uint32_t *pixelsOut);

static inline int BMP_Reduce(int size, int step)
{
  return (size + step - 1) / step;
}
