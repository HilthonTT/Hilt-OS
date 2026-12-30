#include "stdio.h"
#include <core/format.h>
#include <drivers/console/console.h>
#include <drivers/serial.h>
#include <stdarg.h>
#include <stddef.h>

void putc(char c)
{
  SERIAL_PutChar(c);
  CONSOLE_PutChar(c);
}

void puts(const char *str)
{
  while (*str)
  {
    putc(*str);
    str++;
  }
}

static void printf_output(char c, void *context)
{
  (void)context;
  putc(c);
}

void printf(const char *fmt, ...)
{
  va_list args;
  va_start(args, fmt);
  FormatV(printf_output, NULL, fmt, args);
  va_end(args);
}

void cprintf(uint8_t color, const char *fmt, ...)
{
  uint8_t oldColor = CONSOLE_GetColor();
  CONSOLE_SetColor(color);

  va_list args;
  va_start(args, fmt);
  FormatV(printf_output, NULL, fmt, args);
  va_end(args);

  CONSOLE_SetColor(oldColor);
}
