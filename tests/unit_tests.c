// Tests for the parts of the kernel which don't depend on the hardware. They run
// on the host.

#include <core/format.h>
#include <fs/filesystem.h>
#include <mm/heap.h>

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_Failures = 0;

#define CHECK(condition)                                                \
  do                                                                    \
  {                                                                     \
    if (!(condition))                                                   \
    {                                                                   \
      fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #condition);   \
      g_Failures++;                                                     \
    }                                                                   \
  } while (0)

typedef struct
{
  char Text[256];
  size_t Length;
} Output;

static void AppendChar(char c, void *context)
{
  Output *output = (Output *)context;
  output->Text[output->Length++] = c;
}

// Compares the result with the one of the standard library
static void __attribute__((format(printf, 1, 2))) CheckFormat(const char *fmt, ...)
{
  Output actual = {0};
  char expected[256];
  va_list args;

  va_start(args, fmt);
  vsnprintf(expected, sizeof(expected), fmt, args);
  va_end(args);

  va_start(args, fmt);
  FormatV(AppendChar, &actual, fmt, args);
  va_end(args);

  if (strcmp(actual.Text, expected) != 0)
  {
    fprintf(stderr, "format \"%s\": expected \"%s\", got \"%s\"\n", fmt, expected, actual.Text);
    g_Failures++;
  }
}

static void TestFormat(void)
{
  CheckFormat("plain text, 100%%");
  CheckFormat("%c%s%c", '[', "text", ']');
  CheckFormat("%d %s %c %d", 1, "after a number", 'x', 2);
  CheckFormat("%d %i %d %d", 0, -1, INT_MAX, INT_MIN);
  CheckFormat("%u %x %X %o", UINT_MAX, 0xBEEFu, 0xBEEFu, 0755u);
  CheckFormat("%hd %hu %hhd %hhu", (short)-5, (unsigned short)65535, (signed char)-5, (unsigned char)255);
  CheckFormat("%ld %lu", LONG_MIN, ULONG_MAX);
  CheckFormat("%lld %lld %llu %llo", LLONG_MIN, LLONG_MAX, ULLONG_MAX, ULLONG_MAX);
  CheckFormat("[%5d] [%-5d] [%05d] [%2d]", 42, 42, 42, 12345);
  CheckFormat("[%5d] [%-5d] [%05d]", -42, -42, -42);
  CheckFormat("[%8s] [%-8s] [%2s] [%3c]", "abc", "abc", "abc", 'x');
  CheckFormat("[%08x] [%-8x] [%040d]", 0xABCu, 0xABCu, 7);
}

static void CheckPath(const char *directory, const char *path, const char *expected)
{
  char resolved[FS_MAX_PATH];
  if (!FS_ResolvePath(directory, path, resolved) || strcmp(resolved, expected) != 0)
  {
    fprintf(stderr, "path \"%s\" in \"%s\": expected \"%s\"\n", path, directory, expected);
    g_Failures++;
  }
}

static void TestPaths(void)
{
  CheckPath("/", ".", "/");
  CheckPath("/", "..", "/");
  CheckPath("/", "a", "/a");
  CheckPath("/a", "b", "/a/b");
  CheckPath("/a", "/b", "/b");
  CheckPath("/a/b", "..", "/a");
  CheckPath("/a/b", "../../..", "/");
  CheckPath("/a/b", "../c/./d//e/", "/a/c/d/e");
  CheckPath("/a", "...", "/a/...");

  char resolved[FS_MAX_PATH];
  char path[2 * FS_MAX_PATH];

  memset(path, 'x', sizeof(path));
  path[FS_MAX_PATH - 2] = '\0'; // with the slash and the terminator, it just fits
  CHECK(FS_ResolvePath("/", path, resolved) && strlen(resolved) == FS_MAX_PATH - 1);
  CHECK(!FS_ResolvePath("/a", path, resolved));
  path[FS_MAX_PATH - 2] = 'x';
  path[FS_MAX_PATH - 1] = '\0';
  CHECK(!FS_ResolvePath("/", path, resolved));
}

#define HEAP_SIZE (64 * 1024)
#define SLOTS 64

static void TestHeap(void)
{
  uint8_t *memory = malloc(HEAP_SIZE);
  uint8_t *blocks[SLOTS] = {NULL};
  size_t sizes[SLOTS] = {0};

  HEAP_Initialize((uintptr_t)memory + 1, (uintptr_t)memory + HEAP_SIZE); // not aligned
  HeapStats initial = HEAP_GetStats();

  CHECK(kmalloc(0) == NULL);
  CHECK(kmalloc(HEAP_SIZE) == NULL);
  CHECK(kmalloc(SIZE_MAX) == NULL);
  kfree(NULL);

  // allocate and free at random; blocks must keep their contents
  srand(1);
  for (int i = 0; i < 100000; i++)
  {
    int slot = rand() % SLOTS;
    if (blocks[slot] != NULL)
    {
      for (size_t j = 0; j < sizes[slot]; j++)
      {
        if (blocks[slot][j] != slot)
        {
          CHECK(!"block was overwritten");
          return;
        }
      }
      kfree(blocks[slot]);
      blocks[slot] = NULL;
      continue;
    }

    sizes[slot] = 1 + rand() % 3000;
    blocks[slot] = kmalloc(sizes[slot]);
    if (blocks[slot] != NULL)
    {
      CHECK((uintptr_t)blocks[slot] % 16 == 0);
      CHECK(blocks[slot] >= memory && blocks[slot] + sizes[slot] <= memory + HEAP_SIZE);
      memset(blocks[slot], slot, sizes[slot]);
    }
  }

  for (int i = 0; i < SLOTS; i++)
  {
    kfree(blocks[i]);
  }

  // everything must have been merged back into a single block
  HeapStats final = HEAP_GetStats();
  CHECK(final.Total == initial.Total);
  CHECK(final.Used == initial.Used);
  free(memory);
}

int main(void)
{
  TestFormat();
  TestPaths();
  TestHeap();

  return (g_Failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
