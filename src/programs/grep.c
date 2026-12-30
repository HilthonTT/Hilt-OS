#include <hilt.h>

// Prints the lines which contain some text, ignoring case

static char g_Text[1024 * 1024];

static bool StartsWith(const char *text, const char *prefix)
{
  while (*prefix && tolower(*text) == tolower(*prefix))
  {
    text++;
    prefix++;
  }
  return *prefix == '\0';
}

static const char *Find(const char *line, const char *text)
{
  for (; *line; line++)
  {
    if (StartsWith(line, text))
    {
      return line;
    }
  }
  return NULL;
}

int main(int argc, char **argv)
{
  if (argc < 2)
  {
    printf("Usage: grep <text> [file], or: command | grep <text>\n");
    return 1;
  }

  const char *text = argv[1];
  size_t length = strlen(text);
  ReadText((argc > 2) ? argv[2] : NULL, g_Text, sizeof(g_Text));

  char *position = g_Text;
  char *line;
  while ((line = NextLine(&position)) != NULL)
  {
    const char *match = Find(line, text);
    if (match == NULL)
    {
      continue;
    }

    // highlight all of them
    while (match != NULL && length > 0)
    {
      for (; line < match; line++)
      {
        printf("%c", *line);
      }
      SetColor(COLOR_ACCENT);
      for (size_t i = 0; i < length; i++)
      {
        printf("%c", *line++);
      }
      SetColor(COLOR_TEXT);
      match = Find(line, text);
    }
    printf("%s\n", line);
  }
  return 0;
}
