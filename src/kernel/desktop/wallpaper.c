#include "wallpaper.h"
#include "graphics.h"
#include "image.h"
#include <core/minmax.h>
#include <core/memory.h>

#define BLOCK_SIZE 16 // for blurring
#define MAX_BLOCKS 256 // in each direction

#define FALLBACK_TOP 0x2B2A38
#define FALLBACK_BOTTOM 0xB5603F

static uint32_t Hash(uint32_t value)
{
  value = (value ^ 61) ^ (value >> 16);
  value *= 9;
  value ^= value >> 4;
  value *= 0x27D4EB2D;
  return value ^ (value >> 15);
}

// The colors change so slowly that lines could be seen between them: some noise hides
// them
static uint32_t AddNoise(uint32_t color, uint32_t hash)
{
  uint32_t result = 0;
  for (int shift = 0; shift < 24; shift += 8)
  {
    int value = ((color >> shift) & 0xFF) + (int)(hash % 4) - 1;
    result |= (uint32_t)max(min(value, 255), 0) << shift;
  }
  return result;
}

// Average color of a block, and of the ones around it
static uint32_t GetAverage(const uint32_t *pixels, int width, int height, int blockX, int blockY)
{
  uint32_t red = 0, green = 0, blue = 0, count = 0;
  for (int y = (blockY - 1) * BLOCK_SIZE; y < (blockY + 2) * BLOCK_SIZE; y += 3)
  {
    for (int x = (blockX - 1) * BLOCK_SIZE; x < (blockX + 2) * BLOCK_SIZE; x += 3)
    {
      uint32_t color = pixels[max(min(y, height - 1), 0) * width + max(min(x, width - 1), 0)];
      red += (color >> 16) & 0xFF;
      green += (color >> 8) & 0xFF;
      blue += color & 0xFF;
      count++;
    }
  }
  return ((red / count) << 16) | ((green / count) << 8) | (blue / count);
}

static void Blur(const uint32_t *pixels, uint32_t *blurred, int width, int height)
{
  static uint32_t lines[2][MAX_BLOCKS + 1]; // too big for the stack
  int blocks = min(width / BLOCK_SIZE + 1, MAX_BLOCKS);

  for (int y = 0; y < height; y++)
  {
    int blockY = y / BLOCK_SIZE;
    if (y % BLOCK_SIZE == 0)
    {
      for (int i = 0; i <= blocks; i++)
      {
        lines[0][i] = GetAverage(pixels, width, height, i, blockY);
        lines[1][i] = GetAverage(pixels, width, height, i, blockY + 1);
      }
    }

    for (int x = 0; x < width; x++)
    {
      int block = min(x / BLOCK_SIZE, blocks - 1);
      int positionX = x % BLOCK_SIZE * 256 / BLOCK_SIZE;
      int positionY = y % BLOCK_SIZE * 256 / BLOCK_SIZE;
      uint32_t top = GFX_MixColors(lines[0][block], lines[0][block + 1], positionX);
      uint32_t bottom = GFX_MixColors(lines[1][block], lines[1][block + 1], positionX);
      blurred[y * width + x] = AddNoise(GFX_MixColors(top, bottom, positionY), Hash(y * width + x));
    }
  }
}

// GFX_DrawImage draws to the screen, but here it needs to be another buffer
static void DrawImage(const Image *image, uint32_t *pixels, uint32_t *blurred, int width, int height)
{
  if (image->Width == width && image->Height == height)
  {
    memcpy(pixels, image->Pixels, width * height * sizeof(uint32_t));
    return;
  }
  GFX_Initialize(pixels, pixels, blurred, width, height);
  GFX_DrawImage((Rect){0, 0, width, height}, 0, image->Pixels, image->Width, image->Height);
}

bool WALLPAPER_Load(const char *path, uint32_t *pixels, uint32_t *blurred, int width, int height)
{
  Image image;
  bool isLoaded = IMAGE_Load(path, false, &image);
  if (isLoaded)
  {
    DrawImage(&image, pixels, blurred, width, height);
    IMAGE_Free(&image);
  }
  else
  {
    for (int i = 0; i < width * height; i++)
    {
      pixels[i] = AddNoise(GFX_MixColors(FALLBACK_TOP, FALLBACK_BOTTOM, i / width * 255 / height), Hash(i));
    }
  }
  Blur(pixels, blurred, width, height);
  return isLoaded;
}
