#include "font.h"

#define FIRST_CHARACTER ' '
#define CHARACTER_COUNT 95

typedef struct
{
  uint16_t Ascent, LineHeight;
  Glyph Glyphs[CHARACTER_COUNT];
} Font;

// The fonts, followed by the pixels; defined in assets/fonts.asm
extern const uint8_t g_FontData[];

static const Font *GetFont(FontId font)
{
  return &((const Font *)g_FontData)[font];
}

const Glyph *FONT_GetGlyph(FontId font, char c)
{
  uint8_t index = (uint8_t)c - FIRST_CHARACTER;
  return &GetFont(font)->Glyphs[(index < CHARACTER_COUNT) ? index : '?' - FIRST_CHARACTER];
}

const uint8_t *FONT_GetPixels(const Glyph *glyph)
{
  return &g_FontData[glyph->Offset];
}

int FONT_GetAscent(FontId font)
{
  return GetFont(font)->Ascent;
}

int FONT_GetLineHeight(FontId font)
{
  return GetFont(font)->LineHeight;
}

int FONT_GetTextWidth(FontId font, const char *text)
{
  int width = 0;
  for (; *text; text++)
  {
    width += FONT_GetGlyph(font, *text)->Advance;
  }
  return (width + 32) >> 6;
}
