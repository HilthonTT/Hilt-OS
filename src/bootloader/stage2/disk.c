#include "disk.h"
#include "memdefs.h"
#include "x86.h"
#include <core/memory.h>
#include <core/minmax.h>

#define SECTOR_SIZE 512
#define MAX_RETRIES 3

// Some BIOSes don't support more than this in a single extended read
#define MAX_SECTORS_PER_READ 127

_Static_assert(MAX_SECTORS_PER_READ * SECTOR_SIZE <= MEMORY_DISK_BUFFER_SIZE, "disk buffer too small");

bool DISK_Initialize(DISK *disk, uint8_t driveNumber, uint32_t partitionLba)
{
  disk->Id = driveNumber;
  disk->PartitionLba = partitionLba;
  disk->HasExtensions = x86_Disk_HasExtensions(driveNumber);

  if (disk->HasExtensions)
  {
    return true;
  }

  return x86_Disk_GetGeometry(driveNumber, &disk->Sectors, &disk->Heads) &&
         disk->Sectors != 0;
}

// Reads into the disk buffer. Returns the number of sectors read, which can be
// less than count, or 0 if it failed.
static uint32_t DISK_ReadToBuffer(const DISK *disk, uint32_t lba, uint32_t count)
{
  count = min(count, MAX_SECTORS_PER_READ);

  if (disk->HasExtensions)
  {
    const DiskAddressPacket packet = {
        .Size = sizeof(packet),
        .Count = count,
        .Segment = (uint32_t)MEMORY_DISK_BUFFER >> 4,
        .Lba = lba,
    };
    return x86_Disk_ExtendedRead(disk->Id, &packet) ? count : 0;
  }

  uint32_t track = lba / disk->Sectors;
  uint16_t sectorIndex = lba % disk->Sectors;

  // a read can't continue on the next track
  count = min(count, (uint32_t)(disk->Sectors - sectorIndex));

  // sector numbers start at 1
  return x86_Disk_Read(disk->Id, track / disk->Heads, sectorIndex + 1, track % disk->Heads,
                       count, MEMORY_DISK_BUFFER)
             ? count
             : 0;
}

bool DISK_ReadSectors(void *context, uint32_t lba, uint32_t count, void *dataOut)
{
  const DISK *disk = (const DISK *)context;
  uint8_t *u8DataOut = (uint8_t *)dataOut;
  int retries = 0;

  lba += disk->PartitionLba;

  while (count > 0)
  {
    uint32_t read = DISK_ReadToBuffer(disk, lba, count);
    if (read == 0)
    {
      if (++retries >= MAX_RETRIES)
      {
        return false;
      }
      x86_Disk_Reset(disk->Id);
      continue;
    }

    memcpy(u8DataOut, MEMORY_DISK_BUFFER, read * SECTOR_SIZE);
    u8DataOut += read * SECTOR_SIZE;
    lba += read;
    count -= read;
    retries = 0;
  }

  return true;
}
