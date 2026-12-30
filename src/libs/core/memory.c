#include "memory.h"
#include <stdint.h>

// NOTE: GCC is allowed to emit calls to these four functions on its own, even
// in freestanding code, so they must keep the exact standard signatures.

void *memcpy(void *dst, const void *src, size_t num)
{
  void *origDst = dst;
  __asm__ volatile("rep movsb" : "+D"(dst), "+S"(src), "+c"(num) : : "memory");
  return origDst;
}

void *memmove(void *dst, const void *src, size_t num)
{
  uint8_t *u8Dst = (uint8_t *)dst;
  const uint8_t *u8Src = (const uint8_t *)src;

  if (u8Dst <= u8Src || u8Dst >= u8Src + num)
  {
    return memcpy(dst, src, num);
  }

  // the end of src overlaps the start of dst: copy backwards
  while (num-- > 0)
  {
    u8Dst[num] = u8Src[num];
  }

  return dst;
}

void *memset(void *ptr, int value, size_t num)
{
  void *origPtr = ptr;
  __asm__ volatile("rep stosb" : "+D"(ptr), "+c"(num) : "a"(value) : "memory");
  return origPtr;
}

int memcmp(const void *ptr1, const void *ptr2, size_t num)
{
  const uint8_t *u8Ptr1 = (const uint8_t *)ptr1;
  const uint8_t *u8Ptr2 = (const uint8_t *)ptr2;

  for (size_t i = 0; i < num; i++)
  {
    if (u8Ptr1[i] != u8Ptr2[i])
    {
      return u8Ptr1[i] - u8Ptr2[i];
    }
  }

  return 0;
}
