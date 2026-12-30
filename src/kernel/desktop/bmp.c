#include "bmp.h"
#include <core/memory.h>

#define HEADERS_SIZE 54
#define INFO_SIZE 40 // of the second header; newer versions are bigger
#define MAX_SIZE 8192 // in each direction, so nothing overflows

// where the fields are
#define FIELD_FILE_SIZE 2
#define FIELD_PIXELS 10
#define FIELD_INFO_SIZE 14
#define FIELD_WIDTH 18
#define FIELD_HEIGHT 22 // negative if the first line is the one at the top
#define FIELD_PLANES 26
#define FIELD_BITS 28
#define FIELD_COMPRESSION 30

static uint32_t Read(const uint8_t *file, int position, int bytes)
{
  uint32_t value = 0;
  for (int i = 0; i < bytes; i++)
  {
    value |= (uint32_t)file[position + i] << (8 * i);
  }
  return value;
}

static void Write(uint8_t *file, int position, uint32_t value)
{
  for (int i = 0; i < 4; i++)
  {
    file[position + i] = value >> (8 * i);
  }
}

// Lines are aligned to 4 bytes
static size_t GetLineSize(int width, int bits)
{
  return ((size_t)width * bits / 8 + 3) & ~(size_t)3;
}

size_t BMP_GetFileSize(int width, int height)
{
  return HEADERS_SIZE + GetLineSize(width, 24) * height;
}

void BMP_Encode(const uint32_t *pixels, int width, int height, uint8_t *fileOut)
{
  size_t lineSize = GetLineSize(width, 24);

  memset(fileOut, 0, BMP_GetFileSize(width, height));
  fileOut[0] = 'B';
  fileOut[1] = 'M';
  Write(fileOut, FIELD_FILE_SIZE, BMP_GetFileSize(width, height));
  Write(fileOut, FIELD_PIXELS, HEADERS_SIZE);
  Write(fileOut, FIELD_INFO_SIZE, INFO_SIZE);
  Write(fileOut, FIELD_WIDTH, width);
  Write(fileOut, FIELD_HEIGHT, height);
  fileOut[FIELD_PLANES] = 1;
  fileOut[FIELD_BITS] = 24;

  for (int y = 0; y < height; y++)
  {
    uint8_t *line = &fileOut[HEADERS_SIZE + (height - 1 - y) * lineSize];
    for (int x = 0; x < width; x++)
    {
      uint32_t color = *pixels++;
      *line++ = color;
      *line++ = color >> 8;
      *line++ = color >> 16;
    }
  }
}

bool BMP_GetSize(const uint8_t *file, size_t size, int *widthOut, int *heightOut)
{
  if (size < HEADERS_SIZE || file[0] != 'B' || file[1] != 'M' || Read(file, FIELD_INFO_SIZE, 4) < INFO_SIZE)
  {
    return false;
  }

  int32_t width = Read(file, FIELD_WIDTH, 4);
  int32_t height = Read(file, FIELD_HEIGHT, 4);
  uint32_t bits = Read(file, FIELD_BITS, 2);
  uint32_t pixels = Read(file, FIELD_PIXELS, 4);
  if (width < 1 || width > MAX_SIZE || height == 0 || height < -MAX_SIZE || height > MAX_SIZE ||
      (bits != 24 && bits != 32) || Read(file, FIELD_COMPRESSION, 4) != 0 || pixels > size)
  {
    return false;
  }

  *widthOut = width;
  *heightOut = (height < 0) ? -height : height;
  return size - pixels >= GetLineSize(width, bits) * *heightOut;
}

void BMP_Decode(const uint8_t *file, int step, uint32_t *pixelsOut)
{
  int width = Read(file, FIELD_WIDTH, 4);
  int height = (int32_t)Read(file, FIELD_HEIGHT, 4);
  int bits = Read(file, FIELD_BITS, 2);
  bool isTopFirst = height < 0;
  const uint8_t *pixels = &file[Read(file, FIELD_PIXELS, 4)];

  height = isTopFirst ? -height : height;
  for (int y = 0; y < height; y += step)
  {
    const uint8_t *line = &pixels[(isTopFirst ? y : height - 1 - y) * GetLineSize(width, bits)];
    for (int x = 0; x < width; x += step)
    {
      *pixelsOut++ = Read(line, x * bits / 8, 3);
    }
  }
}
