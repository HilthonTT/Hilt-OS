#include "jpeg.h"
#include <core/memory.h>
#include <core/minmax.h>

#define BLOCK_SIZE 8
#define BLOCK_LENGTH 64
#define MAX_COMPONENTS 3
#define MAX_SAMPLING 2 // blocks of a component in each direction of a unit
#define MAX_UNIT_SIZE (MAX_SAMPLING * BLOCK_SIZE)
#define TABLE_COUNT 4
#define FAST_BITS 9

#define MARKER_START 0xD8
#define MARKER_END 0xD9
#define MARKER_FRAME_BASELINE 0xC0
#define MARKER_FRAME_EXTENDED 0xC1
#define MARKER_HUFFMAN_TABLES 0xC4
#define MARKER_QUANTIZATION_TABLES 0xDB
#define MARKER_RESTART_INTERVAL 0xDD
#define MARKER_SCAN 0xDA
#define MARKER_RESTART 0xD0 // to 0xD7

typedef struct
{
  uint8_t Symbols[256];
  uint8_t FastLengths[1 << FAST_BITS]; // of the code at the beginning; 0 if it is longer
  uint8_t FastSymbols[1 << FAST_BITS];
  int32_t MaxCodes[17]; // for each length, -1 if there aren't any
  int32_t Offsets[17];  // of the symbols, relative to the code
  bool IsValid;
} HuffmanTable;

typedef struct
{
  uint8_t Id;
  uint8_t Horizontal, Vertical; // sampling
  uint8_t Quantization, DcTable, AcTable;
  int32_t Dc; // of the previous block
} Component;

typedef struct
{
  const uint8_t *Data, *End;
  int Width, Height;
  int ComponentCount;
  Component Components[MAX_COMPONENTS];
  int MaxHorizontal, MaxVertical;
  int RestartInterval;
  uint16_t Quantization[TABLE_COUNT][BLOCK_LENGTH];
  HuffmanTable Dc[TABLE_COUNT], Ac[TABLE_COUNT];

  uint32_t Bits; // the next ones are the highest
  int BitCount;
  bool IsAtMarker; // there is no more data, so the rest is zeros
} Decoder;

static const uint8_t g_ZigZag[BLOCK_LENGTH] = {
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5,
    12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};

// Only one image is decoded at a time, and this is too big for the stack
static Decoder g_Decoder;

// ---- Header ----

static int ReadWord(const uint8_t *data)
{
  return data[0] << 8 | data[1];
}

static bool ReadQuantizationTables(Decoder *decoder, const uint8_t *data, const uint8_t *end)
{
  while (data < end)
  {
    int info = *data++;
    int size = (info >> 4) ? 2 : 1;
    if ((info >> 4) > 1 || (info & 0x0F) >= TABLE_COUNT || end - data < BLOCK_LENGTH * size)
    {
      return false;
    }
    for (int i = 0; i < BLOCK_LENGTH; i++, data += size)
    {
      decoder->Quantization[info & 0x0F][g_ZigZag[i]] = (size == 2) ? ReadWord(data) : *data;
    }
  }
  return true;
}

static bool ReadHuffmanTables(Decoder *decoder, const uint8_t *data, const uint8_t *end)
{
  while (data < end)
  {
    if (end - data < 17 || (data[0] >> 4) > 1 || (data[0] & 0x0F) >= TABLE_COUNT)
    {
      return false;
    }
    HuffmanTable *table = &((data[0] >> 4) ? decoder->Ac : decoder->Dc)[data[0] & 0x0F];
    const uint8_t *counts = data; // for the lengths 1 to 16
    const uint8_t *symbols = data + 17;
    memset(table, 0, sizeof(*table));

    int code = 0, total = 0;
    for (int length = 1; length <= 16; length++)
    {
      int count = counts[length];
      if (total + count > 256 || code + count > (1 << length) || end - symbols < total + count)
      {
        return false;
      }
      table->Offsets[length] = total - code;
      table->MaxCodes[length] = code + count - 1;
      if (count == 0)
      {
        table->MaxCodes[length] = -1;
      }

      for (int i = 0; i < count; i++, code++, total++)
      {
        table->Symbols[total] = symbols[total];
        for (int j = 0; length <= FAST_BITS && j < 1 << (FAST_BITS - length); j++)
        {
          table->FastLengths[(code << (FAST_BITS - length)) + j] = length;
          table->FastSymbols[(code << (FAST_BITS - length)) + j] = symbols[total];
        }
      }
      code <<= 1;
    }
    table->IsValid = true;
    data = symbols + total;
  }
  return true;
}

static bool ReadFrame(Decoder *decoder, const uint8_t *data, const uint8_t *end)
{
  if (end - data < 6 || data[0] != 8 || decoder->ComponentCount != 0)
  {
    return false;
  }
  decoder->Height = ReadWord(data + 1);
  decoder->Width = ReadWord(data + 3);
  int count = data[5];
  if (decoder->Width == 0 || decoder->Height == 0 || decoder->Width > JPEG_MAX_SIZE ||
      decoder->Height > JPEG_MAX_SIZE || (count != 1 && count != 3) || end - data < 6 + 3 * count)
  {
    return false;
  }

  decoder->MaxHorizontal = decoder->MaxVertical = 1;
  for (int i = 0; i < count; i++)
  {
    const uint8_t *info = data + 6 + 3 * i;
    Component *component = &decoder->Components[i];
    component->Id = info[0];
    component->Horizontal = (count == 1) ? 1 : info[1] >> 4;
    component->Vertical = (count == 1) ? 1 : info[1] & 0x0F;
    component->Quantization = info[2];
    if (component->Horizontal < 1 || component->Horizontal > MAX_SAMPLING || component->Vertical < 1 ||
        component->Vertical > MAX_SAMPLING || component->Quantization >= TABLE_COUNT)
    {
      return false;
    }
    decoder->MaxHorizontal = max(decoder->MaxHorizontal, component->Horizontal);
    decoder->MaxVertical = max(decoder->MaxVertical, component->Vertical);
  }
  decoder->ComponentCount = count;
  return true;
}

static bool ReadScan(Decoder *decoder, const uint8_t *data, const uint8_t *end)
{
  int count = decoder->ComponentCount;
  if (count == 0 || end - data < 1 + 2 * count || data[0] != count)
  {
    return false;
  }
  for (int i = 0; i < count; i++)
  {
    Component *component = &decoder->Components[i];
    component->DcTable = data[2 + 2 * i] >> 4;
    component->AcTable = data[2 + 2 * i] & 0x0F;
    if (data[1 + 2 * i] != component->Id || component->DcTable >= TABLE_COUNT || component->AcTable >= TABLE_COUNT ||
        !decoder->Dc[component->DcTable].IsValid || !decoder->Ac[component->AcTable].IsValid)
    {
      return false;
    }
  }
  return true;
}

// Reads everything before the pixels, or only until the size is known
static bool ReadHeader(Decoder *decoder, const uint8_t *data, size_t size, bool onlySize)
{
  const uint8_t *end = data + size;
  memset(decoder, 0, sizeof(*decoder));

  if (size < 2 || data[0] != 0xFF || data[1] != MARKER_START)
  {
    return false;
  }
  data += 2;

  while (end - data >= 4)
  {
    if (data[0] != 0xFF)
    {
      return false;
    }
    int marker = data[1];
    if (marker == 0xFF)
    {
      data++; // padding
      continue;
    }

    int length = ReadWord(data + 2);
    if (length < 2 || end - data < 2 + length)
    {
      return false;
    }
    const uint8_t *content = data + 4;
    data += 2 + length;

    bool isValid = true;
    switch (marker)
    {
    case MARKER_QUANTIZATION_TABLES:
      isValid = ReadQuantizationTables(decoder, content, data);
      break;
    case MARKER_HUFFMAN_TABLES:
      isValid = ReadHuffmanTables(decoder, content, data);
      break;
    case MARKER_RESTART_INTERVAL:
      isValid = length >= 4;
      decoder->RestartInterval = isValid ? ReadWord(content) : 0;
      break;
    case MARKER_FRAME_BASELINE:
    case MARKER_FRAME_EXTENDED:
      if (!ReadFrame(decoder, content, data))
      {
        return false;
      }
      if (onlySize)
      {
        return true;
      }
      break;
    case MARKER_SCAN:
      decoder->Data = data;
      decoder->End = end;
      return ReadScan(decoder, content, data);
    default:
      // the other kinds of frames aren't supported; the rest isn't important
      isValid = marker < 0xC0 || marker > 0xCF;
      break;
    }
    if (!isValid)
    {
      return false;
    }
  }
  return false;
}

// ---- Bits ----

static void FillBits(Decoder *decoder)
{
  while (decoder->BitCount <= 24)
  {
    uint32_t byte = 0;
    if (!decoder->IsAtMarker)
    {
      if (decoder->Data >= decoder->End)
      {
        decoder->IsAtMarker = true;
      }
      else if (*decoder->Data != 0xFF)
      {
        byte = *decoder->Data++;
      }
      else if (decoder->End - decoder->Data >= 2 && decoder->Data[1] == 0)
      {
        byte = 0xFF;
        decoder->Data += 2;
      }
      else
      {
        decoder->IsAtMarker = true;
      }
    }
    decoder->Bits |= byte << (24 - decoder->BitCount);
    decoder->BitCount += 8;
  }
}

static void SkipBits(Decoder *decoder, int count)
{
  decoder->Bits <<= count;
  decoder->BitCount -= count;
}

static int ReadSymbol(Decoder *decoder, const HuffmanTable *table)
{
  FillBits(decoder);
  uint32_t start = decoder->Bits >> (32 - FAST_BITS);
  if (table->FastLengths[start] != 0)
  {
    SkipBits(decoder, table->FastLengths[start]);
    return table->FastSymbols[start];
  }

  for (int length = FAST_BITS + 1; length <= 16; length++)
  {
    int32_t code = decoder->Bits >> (32 - length);
    if (code <= table->MaxCodes[length])
    {
      SkipBits(decoder, length);
      return table->Symbols[(code + table->Offsets[length]) & 0xFF];
    }
  }
  SkipBits(decoder, 16); // invalid code
  return 0;
}

// Number with a sign, which is stored in "count" bits
static int ReadValue(Decoder *decoder, int count)
{
  if (count == 0)
  {
    return 0;
  }
  FillBits(decoder);
  int value = decoder->Bits >> (32 - count);
  SkipBits(decoder, count);
  return (value < 1 << (count - 1)) ? value - (1 << count) + 1 : value;
}

// ---- Blocks ----

static int Limit(int value, int limit)
{
  return max(min(value, limit), -limit);
}

static uint8_t ToByte(int value)
{
  return max(min(value, 255), 0);
}

// Inverse cosine transform, in both directions. The limits are bigger than the values
// of any valid image, and make sure that nothing overflows.
static void Transform(const int32_t input[BLOCK_LENGTH], uint8_t *output, int pitch)
{
  // cos((2 * x + 1) * i * pi / 16) / 2 * 4096, for each x and i; i = 0 is different
  static const int16_t cosines[BLOCK_SIZE][BLOCK_SIZE] = {
      {1448, 2009, 1892, 1703, 1448, 1138, 784, 400},
      {1448, 1703, 784, -400, -1448, -2009, -1892, -1138},
      {1448, 1138, -784, -2009, -1448, 400, 1892, 1703},
      {1448, 400, -1892, -1138, 1448, 1703, -784, -2009},
      {1448, -400, -1892, 1138, 1448, -1703, -784, 2009},
      {1448, -1138, -784, 2009, -1448, -400, 1892, -1703},
      {1448, -1703, 784, 400, -1448, 2009, -1892, 1138},
      {1448, -2009, 1892, -1703, 1448, -1138, 784, -400}};

  int32_t rows[BLOCK_LENGTH]; // 8 times bigger, to be more precise
  bool isUsed[BLOCK_SIZE];

  for (int y = 0; y < BLOCK_SIZE; y++)
  {
    const int32_t *line = &input[y * BLOCK_SIZE];
    int last = BLOCK_SIZE - 1;
    while (last >= 0 && line[last] == 0)
    {
      last--;
    }
    isUsed[y] = last >= 0;
    for (int x = 0; isUsed[y] && x < BLOCK_SIZE; x++)
    {
      int32_t sum = 0;
      for (int i = 0; i <= last; i++)
      {
        sum += line[i] * cosines[x][i];
      }
      rows[y * BLOCK_SIZE + x] = Limit(sum >> 9, 1 << 16);
    }
  }

  for (int y = 0; y < BLOCK_SIZE; y++)
  {
    int32_t sums[BLOCK_SIZE];
    for (int x = 0; x < BLOCK_SIZE; x++)
    {
      sums[x] = (128 << 15) + (1 << 14);
    }
    for (int i = 0; i < BLOCK_SIZE; i++)
    {
      for (int x = 0; isUsed[i] && x < BLOCK_SIZE; x++)
      {
        sums[x] += rows[i * BLOCK_SIZE + x] * cosines[y][i];
      }
    }
    for (int x = 0; x < BLOCK_SIZE; x++)
    {
      output[y * pitch + x] = ToByte(sums[x] >> 15);
    }
  }
}

static void ReadBlock(Decoder *decoder, Component *component, bool isReduced, uint8_t *output, int pitch)
{
  const uint16_t *quantization = decoder->Quantization[component->Quantization];
  const HuffmanTable *table = &decoder->Ac[component->AcTable];
  int32_t values[BLOCK_LENGTH] = {0};
  const int limit = 1 << 14;

  int length = ReadSymbol(decoder, &decoder->Dc[component->DcTable]) & 0x0F;
  component->Dc = Limit(component->Dc + ReadValue(decoder, length), 1 << 15);
  values[0] = Limit(component->Dc * quantization[0], limit);

  for (int i = 1; i < BLOCK_LENGTH; i++)
  {
    int symbol = ReadSymbol(decoder, table);
    length = symbol & 0x0F;
    if (length == 0 && symbol != 0xF0)
    {
      break; // the rest is zero
    }
    i += symbol >> 4;
    int value = ReadValue(decoder, length);
    if (i < BLOCK_LENGTH && !isReduced)
    {
      values[g_ZigZag[i]] = Limit(value * quantization[g_ZigZag[i]], limit);
    }
  }

  if (isReduced)
  {
    *output = ToByte(values[0] / 8 + 128); // the average of the block
  }
  else
  {
    Transform(values, output, pitch);
  }
}

static uint32_t ToColor(int light, int blue, int red)
{
  blue -= 128;
  red -= 128;
  return (uint32_t)ToByte(light + ((red * 359 + 128) >> 8)) << 16 |
         (uint32_t)ToByte(light - ((blue * 88 + red * 183 - 128) >> 8)) << 8 |
         ToByte(light + ((blue * 454 + 128) >> 8));
}

static void Restart(Decoder *decoder)
{
  decoder->Bits = 0;
  decoder->BitCount = 0;
  decoder->IsAtMarker = false;
  for (int i = 0; i < decoder->ComponentCount; i++)
  {
    decoder->Components[i].Dc = 0;
  }

  // continue after the marker, if it is where it should be
  if (decoder->End - decoder->Data >= 2 && decoder->Data[0] == 0xFF && (decoder->Data[1] & 0xF8) == MARKER_RESTART)
  {
    decoder->Data += 2;
  }
}

bool JPEG_GetSize(const uint8_t *data, size_t size, int *widthOut, int *heightOut)
{
  if (!ReadHeader(&g_Decoder, data, size, true))
  {
    return false;
  }
  *widthOut = g_Decoder.Width;
  *heightOut = g_Decoder.Height;
  return true;
}

bool JPEG_Decode(const uint8_t *data, size_t size, bool isReduced, uint32_t *pixelsOut)
{
  Decoder *decoder = &g_Decoder;
  if (!ReadHeader(decoder, data, size, false))
  {
    return false;
  }

  int blockSize = isReduced ? 1 : BLOCK_SIZE;
  int width = isReduced ? JPEG_Reduce(decoder->Width) : decoder->Width;
  int height = isReduced ? JPEG_Reduce(decoder->Height) : decoder->Height;
  int unitWidth = decoder->MaxHorizontal * blockSize;
  int unitHeight = decoder->MaxVertical * blockSize;
  uint8_t samples[MAX_COMPONENTS][MAX_UNIT_SIZE * MAX_UNIT_SIZE];
  int unitCount = 0;

  memset(samples, 128, sizeof(samples)); // gray images don't have the others

  for (int unitY = 0; unitY < height; unitY += unitHeight)
  {
    for (int unitX = 0; unitX < width; unitX += unitWidth)
    {
      if (decoder->RestartInterval != 0 && unitCount != 0 && unitCount % decoder->RestartInterval == 0)
      {
        Restart(decoder);
      }
      unitCount++;

      for (int i = 0; i < decoder->ComponentCount; i++)
      {
        Component *component = &decoder->Components[i];
        for (int j = 0; j < component->Horizontal * component->Vertical; j++)
        {
          int x = j % component->Horizontal * blockSize;
          int y = j / component->Horizontal * blockSize;
          ReadBlock(decoder, component, isReduced, &samples[i][y * MAX_UNIT_SIZE + x], MAX_UNIT_SIZE);
        }
      }

      // the colors can have fewer samples than the light
      int shiftX[MAX_COMPONENTS], shiftY[MAX_COMPONENTS];
      for (int i = 0; i < MAX_COMPONENTS; i++)
      {
        shiftX[i] = i < decoder->ComponentCount && decoder->Components[i].Horizontal < decoder->MaxHorizontal;
        shiftY[i] = i < decoder->ComponentCount && decoder->Components[i].Vertical < decoder->MaxVertical;
      }
      for (int y = 0; y < min(unitHeight, height - unitY); y++)
      {
        const uint8_t *lines[MAX_COMPONENTS];
        for (int i = 0; i < MAX_COMPONENTS; i++)
        {
          lines[i] = &samples[i][(y >> shiftY[i]) * MAX_UNIT_SIZE];
        }
        uint32_t *output = &pixelsOut[(unitY + y) * width + unitX];
        for (int x = 0; x < min(unitWidth, width - unitX); x++)
        {
          output[x] = ToColor(lines[0][x >> shiftX[0]], lines[1][x >> shiftX[1]], lines[2][x >> shiftX[2]]);
        }
      }
    }
  }
  return true;
}
