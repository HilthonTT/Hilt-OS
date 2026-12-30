#include "memdetect.h"
#include "x86.h"

bool Memory_Detect(BootParams *params)
{
  uint32_t continuationId = 0;

  params->MemoryRegionCount = 0;

  while (params->MemoryRegionCount < BOOT_MAX_MEMORY_REGIONS)
  {
    MemoryRegion region;
    if (!x86_Memory_GetNextRegion(&region, &continuationId))
    {
      break; // some BIOSes report the end of the list as an error
    }

    if (region.Length > 0)
    {
      params->MemoryRegions[params->MemoryRegionCount++] = region;
    }

    if (continuationId == 0)
    {
      break;
    }
  }

  return params->MemoryRegionCount > 0;
}
