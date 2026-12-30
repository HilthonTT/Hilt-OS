#include <hilt.h>
#include <window.h>

// Breaks the rules in different ways, to show (and test) that the kernel survives

static int Recurse(volatile int *previous)
{
  volatile int data[256];
  data[0] = *previous + 1;
  return Recurse(data) + data[0];
}

static void OpenWindow(void)
{
  WindowOptions options = {.Title = "Fault", .Width = 300, .Height = 200};
  if (!CreateWindow(&options))
  {
    printf("This needs the desktop\n");
    Exit(1);
  }
}

static bool IsAccepted(const WindowShape *shape, uint32_t count)
{
  WindowContents contents = {shape, count, "text", 5};
  return SystemCall(SYSCALL_SHOW_WINDOW, (uint32_t)&contents, 0, 0, 0) == 0;
}

// Sends things to the desktop that it can't draw
static void ShowWrongShapes(void)
{
  static const WindowShape wrong[] = {
      {.Kind = 200},
      {.Kind = SHAPE_SYMBOL, .Style = 200},
      {.Kind = SHAPE_TEXT, .Style = 200},
      {.Kind = SHAPE_TEXT, .Text = 5},
      {.Kind = SHAPE_TEXT, .Text = 0xFFFFFFFF},
  };
  // these are strange, but only the part inside of the window is visible
  static const WindowShape strange[] = {
      {.Kind = SHAPE_FILL, .Corners = {255, 255, 255, 255}, .X = -32768, .Y = -32768, .Width = 32767, .Height = 32767},
      {.Kind = SHAPE_FILL, .Color = 0xFFFFFFFF, .Width = -5, .Height = -5},
      {.Kind = SHAPE_FILL, .Color = 0xFFFFFFFF, .X = -30000, .Y = -30000, .Width = 32767, .Height = 32767},
      {.Kind = SHAPE_OUTLINE, .Corners = {255, 0, 255, 0}, .Color = 0xFFFFFFFF, .Width = 1, .Height = 1},
      {.Kind = SHAPE_CLIP, .X = 32767, .Y = 32767, .Width = 32767, .Height = 32767},
      {.Kind = SHAPE_TEXT_LIMITED, .Color = 0xFFFFFFFF, .X = 32767, .Width = -32768},
  };

  OpenWindow();
  for (size_t i = 0; i < SIZE(wrong); i++)
  {
    printf("%s", IsAccepted(&wrong[i], 1) ? "accepted " : "refused ");
  }
  printf("%s\n", IsAccepted(strange, SIZE(strange)) ? "accepted" : "refused");
  Sleep(300); // it is on the screen
  IsAccepted((const WindowShape *)0x100000, 1); // memory of the kernel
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
  else if (strcmp(kind, "window") == 0)
  {
    ShowWrongShapes();
  }
  else if (strcmp(kind, "hang") == 0) // like loop, but with a window
  {
    OpenWindow();
    for (;;)
    {
    }
  }
  else if (strcmp(kind, "loop") == 0)
  {
    for (;;)
    {
    }
  }
  else
  {
    printf("Usage: fault null | kernel | code | halt | divide | stack | syscall | window | hang | loop\n");
    return 1;
  }

  printf("The kernel didn't notice!\n");
  return 1;
}
