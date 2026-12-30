#include <hilt.h>

// Sorts lines alphabetically

#define MAX_LINES 32768

static char g_Text[1024 * 1024];
static char *g_Lines[MAX_LINES];

// Moves a line down until the ones below it are smaller (heapsort never needs
// more memory, and is fast with any input)
static void SiftDown(uint32_t position, uint32_t count)
{
  for (;;)
  {
    uint32_t child = 2 * position + 1;
    if (child >= count)
    {
      return;
    }
    if (child + 1 < count && strcmp(g_Lines[child], g_Lines[child + 1]) < 0)
    {
      child++;
    }
    if (strcmp(g_Lines[position], g_Lines[child]) >= 0)
    {
      return;
    }

    char *line = g_Lines[position];
    g_Lines[position] = g_Lines[child];
    g_Lines[child] = line;
    position = child;
  }
}

int main(int argc, char **argv)
{
  uint32_t count = 0;
  char *position = g_Text;
  char *line;

  ReadText((argc > 1) ? argv[1] : NULL, g_Text, sizeof(g_Text));
  while ((line = NextLine(&position)) != NULL)
  {
    if (count == MAX_LINES)
    {
      printf("sort: too many lines\n");
      return 1;
    }
    g_Lines[count++] = line;
  }

  for (uint32_t i = count / 2; i > 0; i--)
  {
    SiftDown(i - 1, count);
  }
  for (uint32_t end = count; end > 1; end--)
  {
    line = g_Lines[0];
    g_Lines[0] = g_Lines[end - 1];
    g_Lines[end - 1] = line;
    SiftDown(0, end - 1);
  }

  for (uint32_t i = 0; i < count; i++)
  {
    printf("%s\n", g_Lines[i]);
  }
  return 0;
}
