#include <hilt.h>

// Waits, for example between the commands of a script

#define MAX_SECONDS (24 * 60 * 60)

int main(int argc, char **argv)
{
  int seconds;
  if (argc != 2 || !ParseCount(argv[1], &seconds) || seconds > MAX_SECONDS)
  {
    printf("Usage: sleep <seconds>\n");
    return 1;
  }
  Sleep(seconds * 1000);
  return 0;
}
