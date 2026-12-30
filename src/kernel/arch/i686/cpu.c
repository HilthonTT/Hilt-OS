#include "cpu.h"
#include <core/memory.h>
#include <core/string.h>
#include <cpuid.h>

void CPU_GetName(char nameOut[CPU_NAME_SIZE])
{
  unsigned eax, ebx, ecx, edx;
  unsigned name[13] = {0};

  // the name is returned by 3 functions, 16 bytes each
  if (__get_cpuid(0x80000004, &name[8], &name[9], &name[10], &name[11]))
  {
    __get_cpuid(0x80000002, &name[0], &name[1], &name[2], &name[3]);
    __get_cpuid(0x80000003, &name[4], &name[5], &name[6], &name[7]);
  }
  else if (__get_cpuid(0, &eax, &ebx, &ecx, &edx)) // old processors only have a vendor
  {
    name[0] = ebx;
    name[1] = edx;
    name[2] = ecx;
  }

  // some names begin with spaces
  const char *text = (const char *)name;
  while (*text == ' ')
  {
    text++;
  }
  strcpy(nameOut, *text ? text : "unknown");
}
