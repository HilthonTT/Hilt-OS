#include "hilt.h"
#include <core/format.h>

int SystemCall(Syscall number, uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
  int result;
  __asm__ volatile("int %1"
                   : "=a"(result)
                   : "i"(SYSCALL_INTERRUPT), "a"(number), "b"(a), "c"(b), "d"(c), "S"(d)
                   : "memory");
  return result;
}

void Exit(int code)
{
  for (;;)
  {
    SystemCall(SYSCALL_EXIT, code, 0, 0, 0);
  }
}

typedef struct
{
  char Data[256];
  uint32_t Length;
} OutputBuffer;

static void Flush(OutputBuffer *buffer)
{
  SystemCall(SYSCALL_WRITE, (uint32_t)buffer->Data, buffer->Length, 0, 0);
  buffer->Length = 0;
}

static void PutChar(char c, void *context)
{
  OutputBuffer *buffer = (OutputBuffer *)context;
  buffer->Data[buffer->Length++] = c;
  if (buffer->Length == sizeof(buffer->Data))
  {
    Flush(buffer);
  }
}

void printf(const char *fmt, ...)
{
  OutputBuffer buffer;
  buffer.Length = 0;

  va_list args;
  va_start(args, fmt);
  FormatV(PutChar, &buffer, fmt, args);
  va_end(args);
  Flush(&buffer);
}

typedef struct
{
  char *Text;
  size_t Size, Length;
} StringBuffer;

static void AppendChar(char c, void *context)
{
  StringBuffer *buffer = (StringBuffer *)context;
  if (buffer->Length + 1 < buffer->Size)
  {
    buffer->Text[buffer->Length++] = c;
  }
}

void snprintf(char *text, size_t size, const char *fmt, ...)
{
  StringBuffer buffer = {text, size, 0};

  va_list args;
  va_start(args, fmt);
  FormatV(AppendChar, &buffer, fmt, args);
  va_end(args);
  text[buffer.Length] = '\0';
}

void SetColor(Color color)
{
  SystemCall(SYSCALL_SET_COLOR, color, 0, 0, 0);
}

int ReadKey(void)
{
  return SystemCall(SYSCALL_READ_KEY, true, 0, 0, 0);
}

int TryReadKey(void)
{
  return SystemCall(SYSCALL_READ_KEY, false, 0, 0, 0);
}

void Sleep(uint32_t milliseconds)
{
  SystemCall(SYSCALL_SLEEP, milliseconds, 0, 0, 0);
}

uint32_t GetTime(void)
{
  return SystemCall(SYSCALL_GET_TIME, 0, 0, 0, 0);
}

int ReadFile(const char *path, void *buffer, uint32_t size)
{
  return SystemCall(SYSCALL_READ_FILE, (uint32_t)path, (uint32_t)buffer, size, 0);
}

bool WriteFile(const char *path, const void *data, uint32_t size)
{
  return SystemCall(SYSCALL_WRITE_FILE, (uint32_t)path, (uint32_t)data, size, 0) == 0;
}

bool ReadDirectory(const char *path, uint32_t index, DirectoryEntry *entryOut)
{
  return SystemCall(SYSCALL_READ_DIRECTORY, (uint32_t)path, index, (uint32_t)entryOut, 0) == 1;
}

static void __attribute__((noreturn)) Fail(const char *name, const char *error)
{
  SetColor(COLOR_ERROR);
  printf("%s: %s\n", name, error);
  Exit(1);
}

uint32_t ReadText(const char *path, char *buffer, uint32_t size)
{
  uint32_t length = 0;

  if (path != NULL)
  {
    int fileSize = ReadFile(path, buffer, size - 1);
    if (fileSize < 0)
    {
      Fail(path, "can't read this file");
    }
    length = fileSize;
  }
  else
  {
    int read;
    while (length < size && (read = SystemCall(SYSCALL_READ_INPUT, (uint32_t)&buffer[length], size - length, 0, 0)) > 0)
    {
      length += read;
    }
  }

  if (length >= size)
  {
    Fail(path ? path : "input", "too big");
  }
  buffer[length] = '\0';
  return length;
}

DateTime GetDate(void)
{
  DateTime date;
  SystemCall(SYSCALL_GET_DATE, (uint32_t)&date, 0, 0, 0);
  return date;
}

bool PlayTone(uint32_t frequency, uint32_t milliseconds)
{
  return SystemCall(SYSCALL_PLAY_TONE, frequency, milliseconds, 0, 0) == 0;
}

bool ParseCount(const char *text, int *numberOut)
{
  int number = 0;
  if (*text == '\0')
  {
    return false;
  }
  for (; *text; text++)
  {
    if (!isdigit(*text) || __builtin_mul_overflow(number, 10, &number) ||
        __builtin_add_overflow(number, *text - '0', &number))
    {
      return false;
    }
  }
  *numberOut = number;
  return true;
}

char *NextLine(char **position)
{
  char *line = *position;
  if (*line == '\0')
  {
    return NULL;
  }

  char *end = strchr(line, '\n');
  if (end != NULL)
  {
    *end = '\0';
    *position = end + 1;
  }
  else
  {
    *position = line + strlen(line);
  }
  return line;
}

void ClearScreen(void)
{
  SystemCall(SYSCALL_CLEAR, 0, 0, 0, 0);
}

void GetScreenSize(int *widthOut, int *heightOut)
{
  uint32_t size = SystemCall(SYSCALL_GET_SCREEN, 0, 0, 0, 0);
  *widthOut = size & 0xFFFF;
  *heightOut = size >> 16;
}

void Draw(int x, int y, char c, Color color)
{
  SystemCall(SYSCALL_DRAW, x, y, (uint8_t)c, color);
}

void DrawString(int x, int y, const char *text, Color color)
{
  for (; *text; text++, x++)
  {
    Draw(x, y, *text, color);
  }
}

uint32_t Random(uint32_t limit)
{
  static uint32_t state = 0;
  if (state == 0)
  {
    state = GetTime() | 1;
  }

  // xorshift
  state ^= state << 13;
  state ^= state >> 17;
  state ^= state << 5;
  return state % limit;
}
