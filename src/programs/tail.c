#include <hilt.h>

// Prints the last lines of a text

#define DEFAULT_COUNT 10

static char g_Text[1024 * 1024];

int main(int argc, char **argv)
{
  int count = DEFAULT_COUNT;
  if (argc > 1 && argv[1][0] == '-')
  {
    if (!ParseCount(&argv[1][1], &count))
    {
      printf("Usage: tail [-lines] [file], for example: tail -5 readme.txt\n");
      return 1;
    }
    argc--;
    argv++;
  }

  char *position = g_Text;
  char *line;
  uint32_t length = ReadText((argc > 1) ? argv[1] : NULL, g_Text, sizeof(g_Text));
  // skip the lines before them
  int total = 0;
  for (uint32_t i = 0; i < length; i++)
  {
    total += (g_Text[i] == '\n' || i == length - 1); // the last line can end without a '\n'
  }
  for (int i = 0; (line = NextLine(&position)) != NULL; i++)
  {
    if (i >= total - count)
    {
      printf("%s\n", line);
    }
  }
  return 0;
}
