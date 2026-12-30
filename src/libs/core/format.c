#include "format.h"
#include "ctype.h"
#include "string.h"
#include <stdbool.h>
#include <stdint.h>

#define MAX_DIGITS 22 // enough for a 64-bit number in octal

typedef enum
{
  LENGTH_SHORT_SHORT,
  LENGTH_SHORT,
  LENGTH_DEFAULT,
  LENGTH_LONG,
  LENGTH_LONG_LONG,
} Length;

typedef struct
{
  bool LeftAlign;
  bool ZeroPad;
  int Width;
  Length Length;
} FormatSpec;

typedef struct
{
  FormatOutput Output;
  void *Context;
} Writer;

static void WriteRepeated(const Writer *writer, char c, int count)
{
  for (int i = 0; i < count; i++)
  {
    writer->Output(c, writer->Context);
  }
}

static void WriteText(const Writer *writer, const char *text, int length)
{
  for (int i = 0; i < length; i++)
  {
    writer->Output(text[i], writer->Context);
  }
}

static void WritePadded(const Writer *writer, const FormatSpec *spec, const char *text, int length)
{
  int padding = spec->Width - length;

  if (!spec->LeftAlign)
  {
    WriteRepeated(writer, ' ', padding);
  }

  WriteText(writer, text, length);

  if (spec->LeftAlign)
  {
    WriteRepeated(writer, ' ', padding);
  }
}

static void WriteNumber(const Writer *writer, const FormatSpec *spec,
                        unsigned long long number, bool negative, unsigned radix, bool uppercase)
{
  const char *digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";
  char buffer[MAX_DIGITS + 1]; // +1 for the sign
  int pos = sizeof(buffer);

  // convert number to ASCII, starting with the last digit
  do
  {
    buffer[--pos] = digits[number % radix];
    number /= radix;
  } while (number > 0);

  int length = sizeof(buffer) - pos;

  if (spec->ZeroPad && !spec->LeftAlign)
  {
    // the sign goes before the zeros
    if (negative)
    {
      writer->Output('-', writer->Context);
    }
    WriteRepeated(writer, '0', spec->Width - length - (negative ? 1 : 0));
    WriteText(writer, &buffer[pos], length);
    return;
  }

  if (negative)
  {
    buffer[--pos] = '-';
    length++;
  }
  WritePadded(writer, spec, &buffer[pos], length);
}

static const char *ParseSpec(const char *fmt, FormatSpec *spec)
{
  *spec = (FormatSpec){.Length = LENGTH_DEFAULT};

  for (;; fmt++)
  {
    if (*fmt == '-')
    {
      spec->LeftAlign = true;
    }
    else if (*fmt == '0')
    {
      spec->ZeroPad = true;
    }
    else
    {
      break;
    }
  }

  while (isdigit(*fmt))
  {
    spec->Width = spec->Width * 10 + (*fmt++ - '0');
  }

  if (*fmt == 'h')
  {
    spec->Length = LENGTH_SHORT;
    if (*++fmt == 'h')
    {
      spec->Length = LENGTH_SHORT_SHORT;
      fmt++;
    }
  }
  else if (*fmt == 'l')
  {
    spec->Length = LENGTH_LONG;
    if (*++fmt == 'l')
    {
      spec->Length = LENGTH_LONG_LONG;
      fmt++;
    }
  }

  return fmt;
}

void FormatV(FormatOutput output, void *context, const char *fmt, va_list argsIn)
{
  const Writer writer = {output, context};

  // work on a copy: a va_list parameter may be an array type
  va_list args;
  va_copy(args, argsIn);

  while (*fmt)
  {
    if (*fmt != '%')
    {
      output(*fmt++, context);
      continue;
    }

    FormatSpec spec;
    fmt = ParseSpec(fmt + 1, &spec);
    char specifier = *fmt;

    if (specifier == '\0')
    {
      break; // the string ended in the middle of a specifier
    }
    fmt++;

    switch (specifier)
    {
    case 'c':
    {
      char c = (char)va_arg(args, int);
      WritePadded(&writer, &spec, &c, 1);
      break;
    }

    case 's':
    {
      const char *str = va_arg(args, const char *);
      if (str == NULL)
      {
        str = "(null)";
      }
      WritePadded(&writer, &spec, str, (int)strlen(str));
      break;
    }

    case '%':
      output('%', context);
      break;

    case 'd':
    case 'i':
    {
      long long number;
      switch (spec.Length)
      {
      case LENGTH_LONG_LONG:
        number = va_arg(args, long long);
        break;
      case LENGTH_LONG:
        number = va_arg(args, long);
        break;
      case LENGTH_SHORT:
        number = (short)va_arg(args, int);
        break;
      case LENGTH_SHORT_SHORT:
        number = (signed char)va_arg(args, int);
        break;
      default:
        number = va_arg(args, int);
        break;
      }

      // negate as unsigned: -LLONG_MIN does not fit in a long long
      bool negative = number < 0;
      unsigned long long magnitude = negative ? 0ull - (unsigned long long)number : (unsigned long long)number;
      WriteNumber(&writer, &spec, magnitude, negative, 10, false);
      break;
    }

    case 'p':
      spec.ZeroPad = true;
      spec.Width = 2 * sizeof(void *);
      WriteNumber(&writer, &spec, (uintptr_t)va_arg(args, void *), false, 16, false);
      break;

    case 'u':
    case 'x':
    case 'X':
    case 'o':
    {
      unsigned long long number;
      switch (spec.Length)
      {
      case LENGTH_LONG_LONG:
        number = va_arg(args, unsigned long long);
        break;
      case LENGTH_LONG:
        number = va_arg(args, unsigned long);
        break;
      case LENGTH_SHORT:
        number = (unsigned short)va_arg(args, unsigned int);
        break;
      case LENGTH_SHORT_SHORT:
        number = (unsigned char)va_arg(args, unsigned int);
        break;
      default:
        number = va_arg(args, unsigned int);
        break;
      }

      unsigned radix = (specifier == 'u') ? 10 : (specifier == 'o') ? 8 : 16;
      WriteNumber(&writer, &spec, number, false, radix, specifier == 'X');
      break;
    }

    // ignore invalid specifiers
    default:
      break;
    }
  }

  va_end(args);
}
