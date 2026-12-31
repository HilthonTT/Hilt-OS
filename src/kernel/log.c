#include "log.h"
#include <core/format.h>
#include <drivers/pit.h>
#include <drivers/serial.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define LOG_SIZE (16 * 1024)

// The beginning is overwritten when it is full
static char g_Log[LOG_SIZE];
static uint32_t g_Length = 0; // everything that was written, even if it isn't there anymore
static bool g_IsNewLine = true;

static void Append(char c, void *context)
{
  (void)context;
  g_Log[g_Length++ % LOG_SIZE] = c;
  SERIAL_PutChar(c);
}

static void AppendFormat(const char *fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  FormatV(Append, NULL, fmt, args);
  va_end(args);
}

void LOG_PutChar(char c)
{
  if (g_IsNewLine)
  {
    uint32_t time = PIT_GetMilliseconds();
    AppendFormat("[%5lu.%03lu] ", time / 1000, time % 1000);
  }
  Append(c, NULL);
  g_IsNewLine = (c == '\n');
}

void LOG_Print(void)
{
  uint32_t end = g_Length;
  uint32_t position = 0;

  if (end > LOG_SIZE)
  {
    // the oldest line isn't complete
    position = end - LOG_SIZE;
    while (position < end && g_Log[position++ % LOG_SIZE] != '\n')
    {
    }
  }
  for (; position < end; position++)
  {
    printf("%c", g_Log[position % LOG_SIZE]);
  }
}
