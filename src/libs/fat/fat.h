#pragma once

// FAT12 / FAT16 / FAT32 driver.
//
// It is shared by the bootloader, the kernel and the host tool in tools/fat, so
// it knows nothing about the underlying device: sectors are read and written
// through callbacks. It never allocates memory: volumes and files belong to the caller.
//
// Only 8.3 file names are supported; long file name entries are skipped.

#include <stdbool.h>
#include <stdint.h>

#define FAT_SECTOR_SIZE 512
#define FAT_NAME_SIZE 13 // "FILENAME.EXT" + null terminator

typedef bool (*FAT_ReadSectorsFn)(void *context, uint32_t lba, uint32_t count, void *dataOut);
typedef bool (*FAT_WriteSectorsFn)(void *context, uint32_t lba, uint32_t count, const void *data);

// The date and time are stored in 16 bits each
typedef struct
{
  uint16_t Date, Time;
} FAT_Timestamp;

typedef FAT_Timestamp (*FAT_GetTimeFn)(void);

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

typedef enum
{
  FAT_OK,
  FAT_ERROR_NOT_FOUND,
  FAT_ERROR_INVALID_NAME,
  FAT_ERROR_EXISTS,
  FAT_ERROR_IS_DIRECTORY,
  FAT_ERROR_NOT_EMPTY,
  FAT_ERROR_NO_SPACE,
  FAT_ERROR_READ_ONLY,
  FAT_ERROR_IO,
  FAT_ERROR_INSIDE_ITSELF,
  FAT_ERROR_NO_MEMORY, // only for the callers
} FAT_Status;

typedef struct
{
  FAT_ReadSectorsFn ReadSectors;
  FAT_WriteSectorsFn WriteSectors; // NULL if the volume is read-only
  FAT_GetTimeFn GetTime; // NULL if there is no clock: everything is from 1980
  void *Context;

  FAT_Type Type;
  uint32_t SectorsPerCluster;
  uint32_t ClusterCount;
  uint32_t TotalSectors;
  uint32_t FatLba;
  uint32_t FatCount;
  uint32_t SectorsPerFat;
  uint32_t InfoLba; // FAT32 only: hints about the free space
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

bool FAT_Mount(FAT_Volume *volume, FAT_ReadSectorsFn readSectors, void *context);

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

// ---- Writing (fat_write.c) ----
//
// Files are always written as a whole. Files which are open must not be modified.

// Volumes are read-only until this is called. It uses the context of FAT_Mount.
FAT_Status FAT_EnableWrites(FAT_Volume *volume, FAT_WriteSectorsFn writeSectors);

// For the dates of the files which are written from now on
void FAT_SetClock(FAT_Volume *volume, FAT_GetTimeFn getTime);

// The seconds are rounded down to an even number. Years are from 1980 to 2107.
FAT_Timestamp FAT_EncodeTime(int year, int month, int day, int hour, int minute, int second);

// Reads the whole file allocation table, which is slow. False if it can't be read.
bool FAT_CountFreeClusters(FAT_Volume *volume, uint32_t *countOut);

// Creates a file, or replaces its contents. If it fails, the old ones are kept.
FAT_Status FAT_WriteFile(FAT_Volume *volume, const char *path, const void *data, uint32_t size);

FAT_Status FAT_CreateDirectory(FAT_Volume *volume, const char *path);

// Deletes a file or an empty directory
FAT_Status FAT_Remove(FAT_Volume *volume, const char *path);

// Gives a file or a directory another name, and moves it if the new path is in a different
// directory. Its contents aren't copied. Fails if there is already something there.
FAT_Status FAT_Rename(FAT_Volume *volume, const char *path, const char *newPath);
