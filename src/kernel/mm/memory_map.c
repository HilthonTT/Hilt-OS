#include "memory_map.h"
#include "heap.h"
#include <core/minmax.h>
#include <stdio.h>
#include <sys/syscall.h>

// The addresses after this belong to the programs. Any memory there isn't used.
#define HEAP_MAX_END ((uint64_t)USER_BASE)
#define MIN_HEAP_SIZE 0x00100000

static const BootParams *g_Params;

bool MEMORY_Initialize(const BootParams *params)
{
  g_Params = params;
  uint64_t heapBegin = params->RamdiskAddress + params->RamdiskSize;

  for (uint32_t i = 0; i < params->MemoryRegionCount; i++)
  {
    const MemoryRegion *region = &params->MemoryRegions[i];
    uint64_t end = min(region->Begin + region->Length, HEAP_MAX_END);

    if (region->Type == MEMORY_REGION_USABLE &&
        region->Begin <= heapBegin &&
        end >= heapBegin + MIN_HEAP_SIZE)
    {
      HEAP_Initialize((uintptr_t)heapBegin, (uintptr_t)end);
      return true;
    }
  }

  return false;
}

uint64_t MEMORY_GetUsableSize(void)
{
  uint64_t size = 0;

  for (uint32_t i = 0; i < g_Params->MemoryRegionCount; i++)
  {
    if (g_Params->MemoryRegions[i].Type == MEMORY_REGION_USABLE)
    {
      size += g_Params->MemoryRegions[i].Length;
    }
  }

  return size;
}

static const char *GetTypeName(uint32_t type)
{
  switch (type)
  {
  case MEMORY_REGION_USABLE:
    return "usable";
  case MEMORY_REGION_ACPI_RECLAIMABLE:
    return "ACPI reclaimable";
  case MEMORY_REGION_ACPI_NVS:
    return "ACPI NVS";
  case MEMORY_REGION_BAD:
    return "bad";
  default:
    return "reserved";
  }
}

void MEMORY_PrintMap(void)
{
  for (uint32_t i = 0; i < g_Params->MemoryRegionCount; i++)
  {
    const MemoryRegion *region = &g_Params->MemoryRegions[i];
    Color color = (region->Type == MEMORY_REGION_USABLE) ? COLOR_TEXT : COLOR_MUTED;
    cprintf(color, "  %010llx - %010llx  %s\n",
            region->Begin, region->Begin + region->Length - 1, GetTypeName(region->Type));
  }
}
