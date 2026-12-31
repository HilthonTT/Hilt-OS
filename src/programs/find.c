#include <hilt.h>

// Finds files and directories by their name, in a directory and everything inside of it

#define MAX_PATH 256

static char g_Path[MAX_PATH]; // of the directory which is being read

// A '*' is any text, and a '?' is any character
static bool Matches(const char *name, const char *pattern)
{
  if (*pattern == '*')
  {
    return Matches(name, pattern + 1) || (*name != '\0' && Matches(name + 1, pattern));
  }
  if (*pattern == '\0' || *name == '\0')
  {
    return *pattern == *name;
  }
  return (*pattern == '?' || tolower(*pattern) == tolower(*name)) && Matches(name + 1, pattern + 1);
}

static int Search(const char *pattern)
{
  DirectoryEntry entry;
  size_t length = strlen(g_Path);
  int count = 0;

  for (uint32_t i = 0; ReadDirectory((length > 0) ? g_Path : ".", i, &entry); i++)
  {
    bool needsSlash = length > 0 && g_Path[length - 1] != '/';
    if (entry.Name[0] == '.' || length + needsSlash + strlen(entry.Name) >= MAX_PATH)
    {
      continue;
    }

    snprintf(&g_Path[length], MAX_PATH - length, "%s%s", needsSlash ? "/" : "", entry.Name);
    if (Matches(entry.Name, pattern))
    {
      printf("%s%s\n", g_Path, entry.IsDirectory ? "/" : "");
      count++;
    }
    if (entry.IsDirectory)
    {
      count += Search(pattern);
    }
    g_Path[length] = '\0';
  }
  return count;
}

int main(int argc, char **argv)
{
  char pattern[64];
  DirectoryEntry entry;

  if (argc < 2)
  {
    printf("Usage: find <name> [directory], for example: find *.txt /\n"
           "A * is any text, and a ? is any character. Without them, finds names which contain the text.\n");
    return 1;
  }
  bool isPattern = strchr(argv[1], '*') != NULL || strchr(argv[1], '?') != NULL;
  snprintf(pattern, sizeof(pattern), isPattern ? "%s" : "*%s*", argv[1]);

  if (argc > 2)
  {
    snprintf(g_Path, sizeof(g_Path), "%s", argv[2]);
    if (SystemCall(SYSCALL_READ_DIRECTORY, (uint32_t)g_Path, 0, (uint32_t)&entry, 0) < 0)
    {
      printf("%s: not a directory\n", argv[2]);
      return 1;
    }
  }
  if (Search(pattern) == 0)
  {
    printf("nothing found\n");
  }
  return 0;
}
