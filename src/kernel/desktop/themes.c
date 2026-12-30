#include "themes.h"
#include <core/string.h>

Style g_Style;

const Theme g_Themes[THEME_COUNT] = {
    {
        .Name = "Black",
        .Style = {
            .Glass = 0xD8141416,
            .GlassInactive = 0xEC1B1B1D,
            .Plate = 0xFF0E0E10,
            .Line = 0x26FFFFFF,
            .Card = 0x10FFFFFF,
            .CardActive = 0x24FFFFFF,
            .Field = 0xFF060607,
            .Strong = 0xFFFFFFFF,
            .Text = 0xFFD8D8DD,
            .Muted = 0xFF8F8F98,
            .Accent = 0xFFF4F4F6,
            .OnAccent = 0xFF0E0E10,
            .Error = 0xFFF0716A,
            .Shadow = 130,
        },
        .WaveDark = 0x050506,
        .WaveLight = 0x77777F,
    },
    {
        .Name = "Graphite",
        .Style = {
            .Glass = 0xD42E2E32,
            .GlassInactive = 0xEC38383C,
            .Plate = 0xFF26262A,
            .Line = 0x2CFFFFFF,
            .Card = 0x12FFFFFF,
            .CardActive = 0x28FFFFFF,
            .Field = 0xFF1A1A1D,
            .Strong = 0xFFFFFFFF,
            .Text = 0xFFE0E0E4,
            .Muted = 0xFFA6A6AF,
            .Accent = 0xFFECECEF,
            .OnAccent = 0xFF1C1C1F,
            .Error = 0xFFFF857D,
            .Shadow = 110,
        },
        .WaveDark = 0x1C1C1F,
        .WaveLight = 0xA2A2AA,
    },
    {
        .Name = "Light",
        .Style = {
            .Glass = 0xD8F1F1F3,
            .GlassInactive = 0xECE4E4E7,
            .Plate = 0xFFFAFAFB,
            .Line = 0x2A000000,
            .Card = 0x0C000000,
            .CardActive = 0x1C000000,
            .Field = 0xFFFFFFFF,
            .Strong = 0xFF0C0C0E,
            .Text = 0xFF303036,
            .Muted = 0xFF66666F,
            .Accent = 0xFF18181B,
            .OnAccent = 0xFFFFFFFF,
            .Error = 0xFFBE3229,
            .Shadow = 46,
        },
        .WaveDark = 0x9D9DA5,
        .WaveLight = 0xF7F7F9,
    },
};

int THEME_Find(const char *name)
{
  for (int i = 0; i < THEME_COUNT; i++)
  {
    if (strcmp(g_Themes[i].Name, name) == 0)
    {
      return i;
    }
  }
  return -1;
}
