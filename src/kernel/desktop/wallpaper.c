#include "wallpaper.h"
#include "graphics.h"
#include "image.h"
#include <core/memory.h>
#include <core/minmax.h>

#define BLOCK_SIZE 16 // for blurring
#define MAX_BLOCKS 256 // in each direction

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
  int noise = (int)(hash % 4) - 1; // the same for the three components: it stays gray
  uint32_t result = 0;
  for (int shift = 0; shift < 24; shift += 8)
  {
    int value = ((color >> shift) & 0xFF) + noise;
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
      uint32_t top = COLOR_Mix(lines[0][block], lines[0][block + 1], positionX);
      uint32_t bottom = COLOR_Mix(lines[1][block], lines[1][block + 1], positionX);
      blurred[y * width + x] = AddNoise(COLOR_Mix(top, bottom, positionY), Hash(y * width + x));
    }
  }
}

// ---- Waves ----

// Sheets, one in front of the other, each with a wavy edge that catches the light. Only
// integers are used, because the kernel doesn't use the FPU.

#define SHEET_COUNT 6
#define UNITS 16 // in a pixel, vertically
#define SHADOW_HEIGHT (130 * UNITS) // of a sheet, over the one behind it
#define VIRTUAL_WIDTH 1280 // the size that the numbers below are for
#define VIRTUAL_HEIGHT 800

// 65536 is a full turn; the result goes from -4096 to 4096
static int GetSine(int angle)
{
  int half = angle & 0x7FFF;
  int value = (uint32_t)half * (0x8000 - half) >> 16; // a parabola is close enough
  return (angle & 0x8000) ? -value : value;
}

// Height of the edge of a sheet, in units
static int GetEdge(int sheet, int x)
{
  int base = 190 + sheet * 125 - x * 15 / 100;
  int wave = GetSine(x * 38 + sheet * 5200 + 9000) * (95 - 5 * sheet) + GetSine(x * 71 + sheet * 9400) * 26;
  return base * UNITS + wave / (4096 / UNITS);
}

// How much light there is on a sheet, from 0 to 255; -1 is what is behind all of them
static int GetLight(int sheet, const int *edges, int x, int y)
{
  int depth = (sheet >= 0) ? max(y - edges[sheet], 0) : VIRTUAL_HEIGHT * UNITS;
  int reach = 120 * UNITS + GetSine(x * 27 + sheet * 13000) / 4; // it isn't the same everywhere
  int light = max(reach - depth, 0) * 176 / reach;
  light = light * light / 176 + 14 + 2 * (sheet + 1);
  light += max(3 * UNITS - depth, 0) * 24 / (3 * UNITS); // the edge itself

  // the shadow of the next one
  if (sheet + 1 < SHEET_COUNT)
  {
    int distance = max(edges[sheet + 1] - y, 0);
    if (distance < SHADOW_HEIGHT)
    {
      light = light * (SHADOW_HEIGHT + 2 * distance) / (3 * SHADOW_HEIGHT);
    }
  }
  return min(light, 255);
}

void WALLPAPER_DrawWaves(const Theme *theme, uint32_t *pixels, int width, int height)
{
  int edges[SHEET_COUNT];
  int pixel = UNITS * VIRTUAL_HEIGHT / height; // its height, in units

  for (int x = 0; x < width; x++)
  {
    int virtualX = x * VIRTUAL_WIDTH / width;
    for (int i = 0; i < SHEET_COUNT; i++)
    {
      edges[i] = GetEdge(i, virtualX);
    }

    int sheet = -1;
    for (int y = 0; y < height; y++)
    {
      int virtualY = y * UNITS * VIRTUAL_HEIGHT / height;
      while (sheet + 1 < SHEET_COUNT && virtualY >= edges[sheet + 1])
      {
        sheet++;
      }
      int light = GetLight(sheet, edges, virtualX, virtualY);
      int covered = (sheet >= 0) ? virtualY - edges[sheet] : pixel;
      if (covered < pixel) // smooth edges
      {
        light = (light * covered + GetLight(sheet - 1, edges, virtualX, virtualY) * (pixel - covered)) / pixel;
      }
      uint32_t color = COLOR_Mix(theme->WaveDark, theme->WaveLight, light);
      pixels[y * width + x] = AddNoise(color, Hash(y * width + x));
    }
  }
}

// ---- Images ----

void WALLPAPER_Load(const char *path, const Theme *theme, uint32_t *pixels, uint32_t *blurred, int width, int height)
{
  Image image;
  if (path[0] != '/' || !IMAGE_Load(path, false, &image))
  {
    WALLPAPER_DrawWaves(theme, pixels, width, height);
  }
  else
  {
    if (image.Width == width && image.Height == height)
    {
      memcpy(pixels, image.Pixels, width * height * sizeof(uint32_t));
    }
    else
    {
      // GFX_DrawImage draws to the screen, but here it needs to be another buffer
      GFX_Initialize(pixels, pixels, blurred, width, height);
      GFX_DrawImage((Rect){0, 0, width, height}, 0, image.Pixels, image.Width, image.Height);
    }
    IMAGE_Free(&image);
  }
  Blur(pixels, blurred, width, height);
}
