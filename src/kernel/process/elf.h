#pragma once

#include <stdbool.h>
#include <stdint.h>

// Parser of executable files (32-bit ELF, statically linked). The files can
// contain anything, so nothing in them is trusted.

#define ELF_MAX_SEGMENTS 8

typedef struct
{
  uint32_t Address;
  uint32_t MemorySize;
  uint32_t FileOffset;
  uint32_t FileSize; // the rest of the memory must be 0
  bool Writable;
} ELF_Segment;

typedef struct
{
  uint32_t Entry;
  uint32_t End; // of the last segment
  uint32_t SegmentCount;
  ELF_Segment Segments[ELF_MAX_SEGMENTS];
} ELF_Program;

// False if the file isn't valid. Otherwise, the segments are inside of the file,
// between begin and end in memory, and start at a multiple of the page size.
bool ELF_Parse(const void *file, uint32_t fileSize, uint32_t begin, uint32_t end, ELF_Program *programOut);
