#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  uint32_t *Pixels; // 0xRRGGBB, NULL if there is no image
  int Width, Height;
} Image;

// Loads a JPEG file. A preview is 8 times smaller, and much faster. False if the file is
// not an image that we can read, or there isn't enough memory.
bool IMAGE_Load(const char *path, bool isPreview, Image *imageOut);
void IMAGE_Free(Image *image);

bool IMAGE_IsSupported(const char *name); // only looks at the extension
