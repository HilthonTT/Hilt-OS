#pragma once

// Read-only FAT12 / FAT16 / FAT32 driver.
//
// It is shared by the bootloader, the kernel and the host tool in tools/fat, so
// it knows nothing about the underlying device: sectors are read through a
// callback. It never allocates memory: volumes and files belong to the caller.
//
// Only 8.3 file names are supported; long file name entries are skipped.

#include <stdbool.h>
#include <stdint.h>

#define FAT_SECTOR_SIZE 512
#define FAT_NAME_SIZE 13 // "FILENAME.EXT" + null terminator

typedef bool (*FAT_ReadSectorsFn)(void *context, uint32_t lba, uint32_t count, void *dataOut);

typedef struct
{
  uint8_t Name[11];
  uint8_t Attributes;
  uint8_t _Reserved;
  uint8_t CreatedTimeTenths;
  uint16_t CreatedTime;
  uint16_t CreatedDate;
  uint16_t AccessedDate;
  uint16_t FirstClusterHigh;
  uint16_t ModifiedTime;
  uint16_t ModifiedDate;
  uint16_t FirstClusterLow;
  uint32_t Size;
} __attribute__((packed)) FAT_DirectoryEntry;

enum FAT_Attributes
{
  FAT_ATTRIBUTE_READ_ONLY = 0x01,
  FAT_ATTRIBUTE_HIDDEN = 0x02,
  FAT_ATTRIBUTE_SYSTEM = 0x04,
  FAT_ATTRIBUTE_VOLUME_ID = 0x08,
  FAT_ATTRIBUTE_DIRECTORY = 0x10,
  FAT_ATTRIBUTE_ARCHIVE = 0x20,
  FAT_ATTRIBUTE_LFN = FAT_ATTRIBUTE_READ_ONLY | FAT_ATTRIBUTE_HIDDEN | FAT_ATTRIBUTE_SYSTEM | FAT_ATTRIBUTE_VOLUME_ID
};

typedef enum
{
  FAT_TYPE_12 = 12,
  FAT_TYPE_16 = 16,
  FAT_TYPE_32 = 32,
} FAT_Type;

typedef struct
{
  FAT_ReadSectorsFn ReadSectors;
  void *ReadContext;

  FAT_Type Type;
  uint32_t SectorsPerCluster;
  uint32_t ClusterCount;
  uint32_t TotalSectors;
  uint32_t FatLba;
  uint32_t RootDirLba;     // FAT12/16: the root directory has a fixed location...
  uint32_t RootDirSectors; // ... and size
  uint32_t RootCluster;    // FAT32: the root directory is a normal cluster chain
  uint32_t DataLba;

  // most recently used sector of the file allocation table
  uint32_t CachedFatLba;
  uint8_t FatCache[FAT_SECTOR_SIZE];
} FAT_Volume;

typedef struct
{
  FAT_Volume *Volume;
  bool IsDirectory;
  uint32_t Position;
  uint32_t Size; // not meaningful for directories

  uint32_t CurrentCluster; // 0 for the fixed FAT12/16 root directory
  uint32_t CurrentClusterIndex;

  // sector the current position is in, for reads smaller than a sector
  uint32_t BufferedLba;
  uint8_t Buffer[FAT_SECTOR_SIZE];
} FAT_File;

bool FAT_Mount(FAT_Volume *volume, FAT_ReadSectorsFn readSectors, void *readContext);

// Opens a file or directory. Path components are separated by '/' and names are
// case insensitive; "" and "/" are the root directory.
bool FAT_Open(FAT_Volume *volume, const char *path, FAT_File *fileOut);

// Returns the number of bytes read, which is less than byteCount at the end of
// the file or if an error occurs.
uint32_t FAT_Read(FAT_File *file, uint32_t byteCount, void *dataOut);

// Reads the next file or subdirectory from a directory; false when there are no more.
bool FAT_ReadEntry(FAT_File *directory, FAT_DirectoryEntry *entryOut);

// Converts the on-disk name ("KERNEL  BIN") to a readable one ("kernel.bin")
void FAT_GetEntryName(const FAT_DirectoryEntry *entry, char nameOut[FAT_NAME_SIZE]);
