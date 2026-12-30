#include "calculator.h"
#include <core/ctype.h>
#include <limits.h>
#include <stddef.h>

#define MAX_DEPTH 32 // of parentheses and signs, to protect the stack

typedef struct
{
  const char *Position;
  const char *Error;
  int Depth;
} Parser;

static long long ParseSum(Parser *parser);

static long long Fail(Parser *parser, const char *error)
{
  if (parser->Error == NULL) // the first one is the most useful
  {
    parser->Error = error;
  }
  return 0;
}

static char Peek(Parser *parser)
{
  while (isspace(*parser->Position))
  {
    parser->Position++;
  }
  return *parser->Position;
}

static int GetDigit(char c)
{
  if (isdigit(c))
  {
    return c - '0';
  }
  return isalpha(c) ? tolower(c) - 'a' + 10 : INT_MAX;
}

static long long ParseNumber(Parser *parser)
{
  int radix = 10;
  long long value = 0;

  if (parser->Position[0] == '0' && tolower(parser->Position[1]) == 'x')
  {
    radix = 16;
    parser->Position += 2;
  }

  if (GetDigit(*parser->Position) >= radix)
  {
    return Fail(parser, "expected a number");
  }

  while (GetDigit(*parser->Position) < radix)
  {
    if (__builtin_mul_overflow(value, radix, &value) ||
        __builtin_add_overflow(value, GetDigit(*parser->Position), &value))
    {
      return Fail(parser, "the number is too big");
    }
    parser->Position++;
  }
  return value;
}

static long long ParseFactor(Parser *parser)
{
  long long value;
  char c = Peek(parser);

  if (c != '(' && c != '-')
  {
    return ParseNumber(parser);
  }

  if (++parser->Depth > MAX_DEPTH)
  {
    return Fail(parser, "the expression is too complex");
  }
  parser->Position++;

  if (c == '-')
  {
    if (__builtin_sub_overflow(0, ParseFactor(parser), &value))
    {
      return Fail(parser, "the result is too big");
    }
  }
  else
  {
    value = ParseSum(parser);
    if (Peek(parser) != ')')
    {
      return Fail(parser, "missing )");
    }
    parser->Position++;
  }

  parser->Depth--;
  return value;
}

static long long ParseProduct(Parser *parser)
{
  long long value = ParseFactor(parser);

  for (;;)
  {
    char sign = Peek(parser);
    if (parser->Error != NULL || (sign != '*' && sign != '/' && sign != '%'))
    {
      return value;
    }
    parser->Position++;
    long long right = ParseFactor(parser);

    if (sign == '*')
    {
      if (__builtin_mul_overflow(value, right, &value))
      {
        return Fail(parser, "the result is too big");
      }
      continue;
    }

    if (right == 0)
    {
      return Fail(parser, "division by zero");
    }
    if (value == LLONG_MIN && right == -1)
    {
      return Fail(parser, "the result is too big");
    }
    value = (sign == '/') ? value / right : value % right;
  }
}

static long long ParseSum(Parser *parser)
{
  long long value = ParseProduct(parser);

  for (;;)
  {
    char sign = Peek(parser);
    if (parser->Error != NULL || (sign != '+' && sign != '-'))
    {
      return value;
    }
    parser->Position++;
    long long right = ParseProduct(parser);

    if ((sign == '+') ? __builtin_add_overflow(value, right, &value)
                         : __builtin_sub_overflow(value, right, &value))
    {
      return Fail(parser, "the result is too big");
    }
  }
}

const char *CALCULATOR_Evaluate(const char *expression, long long *resultOut)
{
  Parser parser = {.Position = expression};

  *resultOut = ParseSum(&parser);
  if (Peek(&parser) != '\0')
  {
    Fail(&parser, "unexpected character");
  }
  return parser.Error;
}
