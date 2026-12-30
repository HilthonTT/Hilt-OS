#include <hilt.h>
#include <sys/syscall.h>

// Breaks the rules in different ways, to show (and test) that the kernel survives

static int Recurse(volatile int *previous)
{
  volatile int data[256];
  data[0] = *previous + 1;
  return Recurse(data) + data[0];
}

int main(int argc, char **argv)
{
  const char *kind = (argc > 1) ? argv[1] : "";
  int start = 0;

  if (strcmp(kind, "null") == 0)
  {
    *(volatile int *)0 = 1;
  }
  else if (strcmp(kind, "kernel") == 0)
  {
    *(volatile int *)0x100000 = 1;
  }
  else if (strcmp(kind, "code") == 0)
  {
    *(volatile int *)main = 1;
  }
  else if (strcmp(kind, "halt") == 0)
  {
    __asm__ volatile("cli; hlt");
  }
  else if (strcmp(kind, "divide") == 0)
  {
    __asm__ volatile("divl %2" : : "a"(1), "d"(0), "r"(0) : "cc");
  }
  else if (strcmp(kind, "stack") == 0)
  {
    return Recurse(&start);
  }
  else if (strcmp(kind, "syscall") == 0)
  {
    WriteFile("stolen.txt", (const void *)0x100000, 4096); // memory of the kernel
  }
  else if (strcmp(kind, "loop") == 0)
  {
    for (;;)
    {
    }
  }
  else
  {
    printf("Usage: fault null | kernel | code | halt | divide | stack | syscall | loop\n");
    return 1;
  }

  printf("The kernel didn't notice!\n");
  return 1;
}
