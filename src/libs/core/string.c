#include "string.h"

char *strchr(const char *str, int chr)
{
  // the terminator is part of the string, like in the standard library
  while (*str != (char)chr)
  {
    if (*str++ == '\0')
    {
      return NULL;
    }
  }
  return (char *)str;
}

char *strcpy(char *dst, const char *src)
{
  char *origDst = dst;

  while (*src)
  {
    *dst = *src;
    ++src;
    ++dst;
  }

  *dst = '\0';
  return origDst;
}

size_t strlen(const char *str)
{
  size_t len = 0;
  while (*str)
  {
    ++len;
    ++str;
  }

  return len;
}

int strcmp(const char *str1, const char *str2)
{
  while (*str1 && *str1 == *str2)
  {
    ++str1;
    ++str2;
  }

  return (unsigned char)*str1 - (unsigned char)*str2;
}

char *strrchr(const char *str, int chr)
{
  const char *last = NULL;
  do
  {
    if (*str == (char)chr)
    {
      last = str;
    }
  } while (*str++ != '\0');
  return (char *)last;
}
