#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  uint8_t Id;
  uint32_t PartitionLba;
  bool HasExtensions;

  // geometry, only used without the disk extensions
  uint16_t Sectors;
  uint16_t Heads;
} DISK;

bool DISK_Initialize(DISK *disk, uint8_t driveNumber, uint32_t partitionLba);

// Reads sectors from the boot partition, to any address. The first parameter is
// a DISK*; this function can be used as a FAT_ReadSectorsFn.
bool DISK_ReadSectors(void *disk, uint32_t lba, uint32_t count, void *dataOut);
