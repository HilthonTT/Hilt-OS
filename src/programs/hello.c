#include <hilt.h>

// The smallest useful program: a good place to start writing your own

int main(int argc, char **argv)
{
  printf("Hello, %s!\n", (argc > 1) ? argv[1] : "world");
  return 0;
}
