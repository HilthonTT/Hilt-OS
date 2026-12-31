#include <hilt.h>

// Prints the first lines of a text

#define DEFAULT_COUNT 10

static char g_Text[1024 * 1024];

int main(int argc, char **argv)
{
  int count = DEFAULT_COUNT;
  if (argc > 1 && argv[1][0] == '-')
  {
    if (!ParseCount(&argv[1][1], &count))
    {
      printf("Usage: head [-lines] [file], for example: head -5 readme.txt\n");
      return 1;
    }
    argc--;
    argv++;
  }

  char *position = g_Text;
  char *line;
  ReadText((argc > 1) ? argv[1] : NULL, g_Text, sizeof(g_Text));
  for (int i = 0; i < count && (line = NextLine(&position)) != NULL; i++)
  {
    printf("%s\n", line);
  }
  return 0;
}
