#include "string.h"

char *strchr(const char *str, int chr)
{
  while (*str)
  {
    if (*str == (char)chr)
    {
      return (char *)str;
    }

    ++str;
  }

  return NULL;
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
