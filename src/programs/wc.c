#include <hilt.h>

// Counts lines, words and bytes

static char g_Text[1024 * 1024];

int main(int argc, char **argv)
{
  uint32_t length = ReadText((argc > 1) ? argv[1] : NULL, g_Text, sizeof(g_Text));
  uint32_t lines = 0, words = 0;

  for (uint32_t i = 0; i < length; i++)
  {
    bool isStart = !isspace(g_Text[i]) && (i == 0 || isspace(g_Text[i - 1]));
    words += isStart;
    lines += (g_Text[i] == '\n');
  }

  printf("%lu lines, %lu words, %lu bytes\n", lines, words, length);
  return 0;
}
