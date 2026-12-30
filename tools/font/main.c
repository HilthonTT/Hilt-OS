// Converts fonts to the format of src/kernel/desktop/font.c: the glyphs of the ASCII
// characters in some sizes, already drawn. The result is in the repository, so this
// is only needed to change the fonts.
//
//   font.out <output> <font file>:<size in pixels>[:<extra space>]...

#include <ft2build.h>
#include FT_FREETYPE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIRST_CHARACTER 32
#define CHARACTER_COUNT 95

// These must match src/kernel/desktop/font.c
typedef struct
{
  uint32_t Offset; // of the pixels, from the beginning of the file; one byte each
  uint8_t Width, Height;
  int8_t Left, Top; // position relative to the pen, which is on the baseline
  uint16_t Advance; // in 1/64 of a pixel
  uint16_t _Reserved;
} Glyph;

typedef struct
{
  uint16_t Ascent, LineHeight;
  Glyph Glyphs[CHARACTER_COUNT];
} Font;

static void Check(int condition, const char *message)
{
  if (!condition)
  {
    fprintf(stderr, "font: %s\n", message);
    exit(EXIT_FAILURE);
  }
}

int main(int argc, char **argv)
{
  Check(argc >= 3, "usage: font.out <output> <font file>:<size>...");

  FT_Library library;
  Check(FT_Init_FreeType(&library) == 0, "can't initialize FreeType");

  int fontCount = argc - 2;
  Font *fonts = calloc(fontCount, sizeof(Font));
  FILE *output = fopen(argv[1], "wb");
  Check(fonts != NULL && output != NULL, "can't create the output");

  uint32_t offset = fontCount * sizeof(Font);
  fseek(output, offset, SEEK_SET);

  for (int i = 0; i < fontCount; i++)
  {
    char *size = strrchr(argv[i + 2], ':');
    Check(size != NULL, "missing size");
    int spacing = 0;
    if (strchr(argv[i + 2], ':') != size) // there are two
    {
      spacing = atoi(size + 1);
      *size = '\0';
      size = strrchr(argv[i + 2], ':');
    }
    *size++ = '\0';

    FT_Face face;
    Check(FT_New_Face(library, argv[i + 2], 0, &face) == 0, "can't open the font");
    Check(FT_Set_Pixel_Sizes(face, 0, atoi(size)) == 0, "invalid size");
    fonts[i].Ascent = (face->size->metrics.ascender + 32) >> 6;
    fonts[i].LineHeight = (face->size->metrics.height + 32) >> 6;

    for (int c = 0; c < CHARACTER_COUNT; c++)
    {
      Check(FT_Load_Char(face, FIRST_CHARACTER + c, FT_LOAD_RENDER | FT_LOAD_TARGET_LIGHT) == 0, "missing glyph");
      const FT_GlyphSlot slot = face->glyph;
      Check(slot->bitmap.width < 256 && slot->bitmap.rows < 256, "too big");

      fonts[i].Glyphs[c] = (Glyph){
          .Offset = offset,
          .Width = slot->bitmap.width,
          .Height = slot->bitmap.rows,
          .Left = slot->bitmap_left,
          .Top = slot->bitmap_top,
          .Advance = (slot->linearHoriAdvance + 512) / 1024 + 64 * spacing,
      };
      for (unsigned y = 0; y < slot->bitmap.rows; y++)
      {
        fwrite(slot->bitmap.buffer + (int)y * slot->bitmap.pitch, 1, slot->bitmap.width, output);
      }
      offset += slot->bitmap.width * slot->bitmap.rows;
    }
    FT_Done_Face(face);
  }

  rewind(output);
  fwrite(fonts, sizeof(Font), fontCount, output);
  Check(fclose(output) == 0, "can't write the output");
  return EXIT_SUCCESS;
}
