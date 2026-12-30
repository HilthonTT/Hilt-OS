#include "elf.h"
#include <core/memory.h>
#include <core/minmax.h>

#define PAGE_MASK 0xFFF

typedef struct
{
  uint8_t Magic[4];
  uint8_t Class;
  uint8_t Encoding;
  uint8_t _Reserved[10];
  uint16_t Type;
  uint16_t Machine;
  uint32_t Version;
  uint32_t Entry;
  uint32_t SegmentsOffset;
  uint32_t SectionsOffset;
  uint32_t Flags;
  uint16_t HeaderSize;
  uint16_t SegmentEntrySize;
  uint16_t SegmentCount;
} __attribute__((packed)) Header;

typedef struct
{
  uint32_t Type;
  uint32_t Offset;
  uint32_t VirtualAddress;
  uint32_t PhysicalAddress;
  uint32_t FileSize;
  uint32_t MemorySize;
  uint32_t Flags;
  uint32_t Alignment;
} __attribute__((packed)) SegmentHeader;

#define CLASS_32BIT 1
#define ENCODING_LITTLE_ENDIAN 1
#define TYPE_EXECUTABLE 2
#define MACHINE_X86 3
#define SEGMENT_LOAD 1
#define SEGMENT_WRITABLE 2

// Is offset + size <= limit? The sum could overflow.
static bool Fits(uint32_t offset, uint32_t size, uint32_t limit)
{
  return offset <= limit && size <= limit - offset;
}

bool ELF_Parse(const void *file, uint32_t fileSize, uint32_t begin, uint32_t end, ELF_Program *programOut)
{
  Header header;
  if (fileSize < sizeof(header))
  {
    return false;
  }
  memcpy(&header, file, sizeof(header));

  if (memcmp(header.Magic, "\x7F" "ELF", sizeof(header.Magic)) != 0 ||
      header.Class != CLASS_32BIT || header.Encoding != ENCODING_LITTLE_ENDIAN ||
      header.Type != TYPE_EXECUTABLE || header.Machine != MACHINE_X86 ||
      header.SegmentEntrySize != sizeof(SegmentHeader) ||
      !Fits(header.SegmentsOffset, header.SegmentCount * sizeof(SegmentHeader), fileSize))
  {
    return false;
  }

  *programOut = (ELF_Program){.Entry = header.Entry, .End = begin};

  for (uint32_t i = 0; i < header.SegmentCount; i++)
  {
    SegmentHeader segment;
    memcpy(&segment, (const uint8_t *)file + header.SegmentsOffset + i * sizeof(segment), sizeof(segment));

    if (segment.Type != SEGMENT_LOAD || segment.MemorySize == 0)
    {
      continue;
    }

    if (programOut->SegmentCount == ELF_MAX_SEGMENTS ||
        segment.FileSize > segment.MemorySize ||
        !Fits(segment.Offset, segment.FileSize, fileSize) ||
        segment.VirtualAddress < begin || (segment.VirtualAddress & PAGE_MASK) != 0 ||
        !Fits(segment.VirtualAddress, segment.MemorySize, end))
    {
      return false;
    }

    programOut->Segments[programOut->SegmentCount++] = (ELF_Segment){
        .Address = segment.VirtualAddress,
        .MemorySize = segment.MemorySize,
        .FileOffset = segment.Offset,
        .FileSize = segment.FileSize,
        .Writable = (segment.Flags & SEGMENT_WRITABLE) != 0,
    };
    programOut->End = max(programOut->End, segment.VirtualAddress + segment.MemorySize);
  }

  return programOut->SegmentCount > 0;
}
