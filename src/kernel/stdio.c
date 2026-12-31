#include "stdio.h"
#include <core/format.h>
#include <drivers/serial.h>
#include <log.h>
#include <stdarg.h>

typedef struct
{
  char *Data;
  size_t Size;
  size_t Length; // also counts what didn't fit
} Buffer;

static Buffer g_Capture; // Data is NULL if the output isn't being captured

static void AppendToBuffer(char c, void *context)
{
  Buffer *buffer = (Buffer *)context;
  if (buffer->Length < buffer->Size)
  {
    buffer->Data[buffer->Length] = c;
  }
  buffer->Length++;
}

static void PrintChar(char c, void *context)
{
  (void)context;
  SERIAL_PutChar(c);
  CONSOLE_PutChar(c);
}

static void PrintLogChar(char c, void *context)
{
  (void)context;
  LOG_PutChar(c);
}

static void PrintOrCaptureChar(char c, void *context)
{
  if (g_Capture.Data != NULL)
  {
    AppendToBuffer(c, &g_Capture);
  }
  else
  {
    PrintChar(c, context);
  }
}

void putc(char c)
{
  PrintOrCaptureChar(c, NULL);
}

void putcUncaptured(char c)
{
  PrintChar(c, NULL);
}

void puts(const char *str)
{
  while (*str)
  {
    putc(*str);
    str++;
  }
}

void printf(const char *fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  FormatV(PrintOrCaptureChar, NULL, fmt, args);
  va_end(args);
}

void cprintf(Color color, const char *fmt, ...)
{
  uint8_t oldColor = CONSOLE_GetColor();
  CONSOLE_SetColor(CONSOLE_COLOR(color, COLOR_BACKGROUND));

  va_list args;
  va_start(args, fmt);
  FormatV(PrintOrCaptureChar, NULL, fmt, args);
  va_end(args);

  CONSOLE_SetColor(oldColor);
}

void eprintf(const char *fmt, ...)
{
  uint8_t oldColor = CONSOLE_GetColor();
  CONSOLE_SetColor(CONSOLE_COLOR(COLOR_ERROR, COLOR_BACKGROUND));

  va_list args;
  va_start(args, fmt);
  FormatV(PrintChar, NULL, fmt, args);
  va_end(args);

  CONSOLE_SetColor(oldColor);
}

void dprintf(const char *fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  FormatV(PrintLogChar, NULL, fmt, args);
  va_end(args);
}

void snprintf(char *text, size_t size, const char *fmt, ...)
{
  Buffer buffer = {text, size - 1, 0}; // keep space for the terminator

  va_list args;
  va_start(args, fmt);
  FormatV(AppendToBuffer, &buffer, fmt, args);
  va_end(args);

  text[(buffer.Length < buffer.Size) ? buffer.Length : buffer.Size] = '\0';
}

void StartCapture(char *buffer, size_t size)
{
  g_Capture = (Buffer){buffer, size, 0};
}

size_t StopCapture(void)
{
  g_Capture.Data = NULL;
  return g_Capture.Length;
}

bool IsCapturing(void)
{
  return g_Capture.Data != NULL;
}
