#pragma once

#include <stdbool.h>
#include <stdint.h>

// Hard disks connected to the legacy IDE ports. It waits for the disk instead of
// using interrupts or DMA, which is slow but simple.

#define ATA_SECTOR_SIZE 512
#define ATA_LABEL_SIZE 11

typedef struct
{
  uint16_t Port;
  uint8_t Drive; // 0 or 1
  uint32_t Begin;
  uint32_t SectorCount;
} ATA_Partition;

// Looks in all the disks for a FAT partition with this label. Checking it makes
// sure that we never write to a partition which isn't ours.
bool ATA_FindPartition(const char label[ATA_LABEL_SIZE], ATA_Partition *partitionOut);

// The sector numbers are relative to the partition
bool ATA_Read(const ATA_Partition *partition, uint32_t lba, uint32_t count, void *dataOut);
bool ATA_Write(const ATA_Partition *partition, uint32_t lba, uint32_t count, const void *data);

// Waits until everything is really written, and not only in the cache of the disk
bool ATA_Flush(const ATA_Partition *partition);
