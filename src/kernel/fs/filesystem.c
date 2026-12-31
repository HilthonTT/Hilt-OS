#include "filesystem.h"
#include <core/memory.h>
#include <core/string.h>
#include <drivers/ata.h>
#include <drivers/rtc.h>

typedef struct
{
  uint8_t *Data;
  uint32_t SectorCount;
} Ramdisk;

static Ramdisk g_Ramdisk;
static FAT_Volume g_Volume;
static ATA_Partition g_Partition;
static bool g_IsPersistent = false;
static uint32_t g_ChangeCount = 0;

static bool ReadSectors(void *context, uint32_t lba, uint32_t count, void *dataOut)
{
  const Ramdisk *ramdisk = (const Ramdisk *)context;

  if (lba >= ramdisk->SectorCount || count > ramdisk->SectorCount - lba)
  {
    return false;
  }

  memcpy(dataOut, ramdisk->Data + lba * FAT_SECTOR_SIZE, count * FAT_SECTOR_SIZE);
  return true;
}

static bool WriteSectors(void *context, uint32_t lba, uint32_t count, const void *data)
{
  const Ramdisk *ramdisk = (const Ramdisk *)context;

  if (lba >= ramdisk->SectorCount || count > ramdisk->SectorCount - lba)
  {
    return false;
  }

  memcpy(ramdisk->Data + lba * FAT_SECTOR_SIZE, data, count * FAT_SECTOR_SIZE);
  return true;
}

static FAT_Timestamp GetTime(void)
{
  DateTime now = RTC_GetDateTime();
  return FAT_EncodeTime(now.Year, now.Month, now.Day, now.Hour, now.Minute, now.Second);
}

bool FS_MountRamdisk(uint32_t ramdiskAddress, uint32_t ramdiskSize)
{
  g_Ramdisk.Data = (uint8_t *)ramdiskAddress;
  g_Ramdisk.SectorCount = ramdiskSize / FAT_SECTOR_SIZE;

  if (!FAT_Mount(&g_Volume, ReadSectors, &g_Ramdisk) || FAT_EnableWrites(&g_Volume, WriteSectors) != FAT_OK)
  {
    return false;
  }
  FAT_SetClock(&g_Volume, GetTime);
  return true;
}

static bool ReadPartition(void *context, uint32_t lba, uint32_t count, void *dataOut)
{
  return ATA_Read((const ATA_Partition *)context, lba, count, dataOut);
}

static bool WritePartition(void *context, uint32_t lba, uint32_t count, const void *data)
{
  return ATA_Write((const ATA_Partition *)context, lba, count, data);
}

bool FS_MountDisk(void)
{
  static FAT_Volume volume; // too big for the stack

  if (!ATA_FindPartition(FS_DATA_LABEL, &g_Partition) ||
      !FAT_Mount(&volume, ReadPartition, &g_Partition) ||
      FAT_EnableWrites(&volume, WritePartition) != FAT_OK)
  {
    return false;
  }

  g_Volume = volume;
  FAT_SetClock(&g_Volume, GetTime);
  g_IsPersistent = true;
  return true;
}

bool FS_IsPersistent(void)
{
  return g_IsPersistent;
}

// Makes sure that the changes are on the disk
static FAT_Status Finish(FAT_Status status)
{
  g_ChangeCount++;
  if (g_IsPersistent && !ATA_Flush(&g_Partition) && status == FAT_OK)
  {
    return FAT_ERROR_IO;
  }
  return status;
}

uint32_t FS_GetChangeCount(void)
{
  return g_ChangeCount;
}

const FAT_Volume *FS_GetVolume(void)
{
  return &g_Volume;
}

bool FS_GetSpace(uint32_t *freeOut, uint32_t *totalOut)
{
  static bool isCounted = false;
  static uint32_t freeClusters, countedAt;

  if (!isCounted || countedAt != g_ChangeCount)
  {
    isCounted = FAT_CountFreeClusters(&g_Volume, &freeClusters);
    countedAt = g_ChangeCount;
    if (!isCounted)
    {
      return false;
    }
  }

  // this can't overflow: there can't be more than 2^32 sectors
  *freeOut = freeClusters * g_Volume.SectorsPerCluster / (1024 / FAT_SECTOR_SIZE);
  *totalOut = g_Volume.ClusterCount * g_Volume.SectorsPerCluster / (1024 / FAT_SECTOR_SIZE);
  return true;
}

bool FS_Open(const char *path, FAT_File *fileOut)
{
  return FAT_Open(&g_Volume, path, fileOut);
}

FAT_Status FS_WriteFile(const char *path, const void *data, uint32_t size)
{
  return Finish(FAT_WriteFile(&g_Volume, path, data, size));
}

FAT_Status FS_CreateDirectory(const char *path)
{
  return Finish(FAT_CreateDirectory(&g_Volume, path));
}

FAT_Status FS_Remove(const char *path)
{
  return Finish(FAT_Remove(&g_Volume, path));
}

FAT_Status FS_Rename(const char *path, const char *newPath)
{
  return Finish(FAT_Rename(&g_Volume, path, newPath));
}

const char *FS_GetErrorMessage(FAT_Status status)
{
  switch (status)
  {
  case FAT_OK:
    return "success";
  case FAT_ERROR_NOT_FOUND:
    return "no such file or directory";
  case FAT_ERROR_INVALID_NAME:
    return "invalid name; names have up to 8 characters, plus 3 for the extension";
  case FAT_ERROR_EXISTS:
    return "already exists";
  case FAT_ERROR_IS_DIRECTORY:
    return "is a directory";
  case FAT_ERROR_NOT_EMPTY:
    return "the directory is not empty";
  case FAT_ERROR_NO_SPACE:
    return "not enough space";
  case FAT_ERROR_READ_ONLY:
    return "the file system is read-only";
  case FAT_ERROR_IO:
    return "input/output error";
  case FAT_ERROR_INSIDE_ITSELF:
    return "a directory can't be inside itself";
  case FAT_ERROR_NO_MEMORY:
    return "not enough memory";
  }
  return "unknown error";
}

// Appends the components of a path to an absolute path without a trailing slash
// (the root directory is an empty string)
static bool AppendPath(char *result, size_t *length, const char *path)
{
  while (*path)
  {
    const char *end = strchr(path, '/');
    size_t nameLength = (end != NULL) ? (size_t)(end - path) : strlen(path);

    if (nameLength == 2 && path[0] == '.' && path[1] == '.')
    {
      // remove the last component
      while (*length > 0 && result[--*length] != '/')
      {
      }
    }
    else if (nameLength > 0 && !(nameLength == 1 && path[0] == '.'))
    {
      if (*length + 1 + nameLength >= FS_MAX_PATH)
      {
        return false;
      }
      result[(*length)++] = '/';
      memcpy(&result[*length], path, nameLength);
      *length += nameLength;
    }

    path += nameLength;
    if (*path == '/')
    {
      path++;
    }
  }

  return true;
}

bool FS_ResolvePath(const char *directory, const char *path, char resolvedOut[FS_MAX_PATH])
{
  size_t length = 0;

  if (path[0] != '/' && !AppendPath(resolvedOut, &length, directory))
  {
    return false;
  }
  if (!AppendPath(resolvedOut, &length, path))
  {
    return false;
  }

  if (length == 0)
  {
    resolvedOut[length++] = '/';
  }
  resolvedOut[length] = '\0';
  return true;
}
