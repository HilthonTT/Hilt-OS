#include "ctype.h"

int islower(int chr)
{
  return chr >= 'a' && chr <= 'z';
}

int isupper(int chr)
{
  return chr >= 'A' && chr <= 'Z';
}

int isalpha(int chr)
{
  return islower(chr) || isupper(chr);
}

int isdigit(int chr)
{
  return chr >= '0' && chr <= '9';
}

int isspace(int chr)
{
  return chr == ' ' || (chr >= '\t' && chr <= '\r');
}

int isprint(int chr)
{
  return chr >= ' ' && chr <= '~';
}

int toupper(int chr)
{
  return islower(chr) ? (chr - 'a' + 'A') : chr;
}

int tolower(int chr)
{
  return isupper(chr) ? (chr - 'A' + 'a') : chr;
}
