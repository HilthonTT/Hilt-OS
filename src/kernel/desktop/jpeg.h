#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Decoder for JPEG images. Progressive ones aren't supported. The data can come from
// anywhere, so nothing in it is trusted.

#define JPEG_MAX_SIZE 8192 // width and height

bool JPEG_GetSize(const uint8_t *data, size_t size, int *widthOut, int *heightOut);

// The image can be made 8 times smaller, which is much faster. The buffer needs space
// for JPEG_Reduce(width) * JPEG_Reduce(height) pixels then, and width * height if not.
// If the end of the file is missing, that part of the image is gray.
bool JPEG_Decode(const uint8_t *data, size_t size, bool isReduced, uint32_t *pixelsOut);

static inline int JPEG_Reduce(int length)
{
  return (length + 7) / 8;
}
