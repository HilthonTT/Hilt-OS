#include "ata.h"
#include "pit.h"
#include <arch/i686/io.h>
#include <core/arrays.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <stddef.h>
#include <stdio.h>

// Registers, relative to the port of the channel
#define REG_DATA 0
#define REG_SECTOR_COUNT 2
#define REG_LBA_LOW 3
#define REG_LBA_MIDDLE 4
#define REG_LBA_HIGH 5
#define REG_DRIVE 6
#define REG_STATUS 7
#define REG_COMMAND 7
#define REG_CONTROL 0x206

#define STATUS_ERROR 0x01
#define STATUS_DATA_REQUEST 0x08
#define STATUS_DRIVE_FAULT 0x20
#define STATUS_BUSY 0x80
#define STATUS_NO_CONTROLLER 0xFF

#define COMMAND_READ 0x20
#define COMMAND_WRITE 0x30
#define COMMAND_FLUSH 0xE7
#define COMMAND_IDENTIFY 0xEC

#define CONTROL_NO_INTERRUPTS 0x02
#define DRIVE_LBA 0xE0

#define TIMEOUT 5000 // milliseconds; a disk may have to start spinning
#define MAX_SECTORS_PER_COMMAND 255
#define MAX_LBA 0x0FFFFFFF // 28 bits
#define WORDS_PER_SECTOR (ATA_SECTOR_SIZE / 2)

typedef struct
{
  uint8_t Attributes;
  uint8_t FirstChs[3];
  uint8_t Type;
  uint8_t LastChs[3];
  uint32_t Begin;
  uint32_t SectorCount;
} __attribute__((packed)) PartitionEntry;

#define PARTITION_TABLE_OFFSET 446
#define PARTITION_COUNT 4
#define SIGNATURE_OFFSET 510
#define SIGNATURE 0xAA55

// The label is in a different place in FAT32
#define FAT16_LABEL_OFFSET 43
#define FAT32_LABEL_OFFSET 71

// Waits until the disk finishes a command, or until it wants to transfer data
static bool Wait(uint16_t port, bool forData)
{
  uint64_t deadline = PIT_GetMilliseconds() + TIMEOUT;

  // the status isn't valid during the first 400 ns; reading a port takes about 100
  for (int i = 0; i < 4; i++)
  {
    i686_inb(port + REG_CONTROL);
  }

  do
  {
    uint8_t status = i686_inb(port + REG_STATUS);
    if (status & STATUS_BUSY)
    {
      continue; // the other bits aren't valid
    }
    if (status & (STATUS_ERROR | STATUS_DRIVE_FAULT))
    {
      return false;
    }
    if (!forData || (status & STATUS_DATA_REQUEST))
    {
      return true;
    }
  } while (PIT_GetMilliseconds() < deadline);

  return false;
}

static bool SendCommand(const ATA_Partition *disk, uint8_t command, uint32_t lba, uint32_t count)
{
  i686_outb(disk->Port + REG_DRIVE, DRIVE_LBA | (disk->Drive << 4) | (lba >> 24));
  if (!Wait(disk->Port, false))
  {
    // the error of the previous command stays until there is a new one
    if (i686_inb(disk->Port + REG_STATUS) & STATUS_BUSY)
    {
      return false;
    }
  }

  i686_outb(disk->Port + REG_SECTOR_COUNT, count);
  i686_outb(disk->Port + REG_LBA_LOW, lba & 0xFF);
  i686_outb(disk->Port + REG_LBA_MIDDLE, (lba >> 8) & 0xFF);
  i686_outb(disk->Port + REG_LBA_HIGH, (lba >> 16) & 0xFF);
  i686_outb(disk->Port + REG_COMMAND, command);
  return true;
}

static bool IsInside(const ATA_Partition *partition, uint32_t lba, uint32_t count)
{
  return lba < partition->SectorCount && count <= partition->SectorCount - lba;
}

bool ATA_Read(const ATA_Partition *partition, uint32_t lba, uint32_t count, void *dataOut)
{
  uint8_t *data = (uint8_t *)dataOut;

  if (!IsInside(partition, lba, count))
  {
    return false;
  }

  while (count > 0)
  {
    uint32_t batch = min(count, MAX_SECTORS_PER_COMMAND);
    if (!SendCommand(partition, COMMAND_READ, partition->Begin + lba, batch))
    {
      return false;
    }
    lba += batch;
    count -= batch;

    for (; batch > 0; batch--)
    {
      if (!Wait(partition->Port, true))
      {
        return false;
      }
      i686_ReadWords(partition->Port + REG_DATA, data, WORDS_PER_SECTOR);
      data += ATA_SECTOR_SIZE;
    }
  }
  return true;
}

bool ATA_Write(const ATA_Partition *partition, uint32_t lba, uint32_t count, const void *dataIn)
{
  const uint8_t *data = (const uint8_t *)dataIn;

  if (!IsInside(partition, lba, count))
  {
    return false;
  }

  while (count > 0)
  {
    uint32_t batch = min(count, MAX_SECTORS_PER_COMMAND);
    if (!SendCommand(partition, COMMAND_WRITE, partition->Begin + lba, batch))
    {
      return false;
    }
    lba += batch;
    count -= batch;

    for (; batch > 0; batch--)
    {
      if (!Wait(partition->Port, true))
      {
        return false;
      }
      i686_WriteWords(partition->Port + REG_DATA, data, WORDS_PER_SECTOR);
      data += ATA_SECTOR_SIZE;
    }

    if (!Wait(partition->Port, false)) // the result of the last sector
    {
      return false;
    }
  }
  return true;
}

bool ATA_Flush(const ATA_Partition *partition)
{
  return SendCommand(partition, COMMAND_FLUSH, 0, 0) && Wait(partition->Port, false);
}

// Gives the whole disk as a partition
static bool Identify(uint16_t port, uint8_t drive, ATA_Partition *diskOut)
{
  uint16_t info[WORDS_PER_SECTOR];
  *diskOut = (ATA_Partition){.Port = port, .Drive = drive};

  if (i686_inb(port + REG_STATUS) == STATUS_NO_CONTROLLER)
  {
    return false;
  }

  i686_outb(port + REG_CONTROL, CONTROL_NO_INTERRUPTS);
  if (!SendCommand(diskOut, COMMAND_IDENTIFY, 0, 0) ||
      i686_inb(port + REG_STATUS) == 0 || // there is no drive
      !Wait(port, true))                  // CD drives fail here
  {
    return false;
  }

  i686_ReadWords(port + REG_DATA, info, WORDS_PER_SECTOR);
  diskOut->SectorCount = min(info[60] | ((uint32_t)info[61] << 16), MAX_LBA);
  return diskOut->SectorCount > 0;
}

static bool HasSignature(const uint8_t *sector)
{
  return (sector[SIGNATURE_OFFSET] | (sector[SIGNATURE_OFFSET + 1] << 8)) == SIGNATURE;
}

static bool FindInDisk(const ATA_Partition *disk, const char *label, ATA_Partition *partitionOut)
{
  uint8_t mbr[ATA_SECTOR_SIZE];
  uint8_t sector[ATA_SECTOR_SIZE];

  if (!ATA_Read(disk, 0, 1, mbr) || !HasSignature(mbr))
  {
    return false;
  }

  const PartitionEntry *entries = (const PartitionEntry *)&mbr[PARTITION_TABLE_OFFSET];
  for (int i = 0; i < PARTITION_COUNT; i++)
  {
    const PartitionEntry *entry = &entries[i];

    if (entry->SectorCount == 0 || !IsInside(disk, entry->Begin, entry->SectorCount) ||
        !ATA_Read(disk, entry->Begin, 1, sector) || !HasSignature(sector))
    {
      continue;
    }

    if (memcmp(&sector[FAT16_LABEL_OFFSET], label, ATA_LABEL_SIZE) == 0 ||
        memcmp(&sector[FAT32_LABEL_OFFSET], label, ATA_LABEL_SIZE) == 0)
    {
      *partitionOut = *disk;
      partitionOut->Begin = entry->Begin;
      partitionOut->SectorCount = entry->SectorCount;
      return true;
    }
  }
  return false;
}

bool ATA_FindPartition(const char label[ATA_LABEL_SIZE], ATA_Partition *partitionOut)
{
  static const uint16_t ports[] = {0x1F0, 0x170};

  for (size_t i = 0; i < SIZE(ports); i++)
  {
    for (uint8_t drive = 0; drive < 2; drive++)
    {
      ATA_Partition disk;
      if (!Identify(ports[i], drive, &disk))
      {
        continue;
      }

      dprintf("Found an ATA disk with %lu sectors.\n", disk.SectorCount);
      if (FindInDisk(&disk, label, partitionOut))
      {
        return true;
      }
    }
  }
  return false;
}
