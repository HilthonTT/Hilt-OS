#include "filesystem.h"
#include <core/memory.h>
#include <core/string.h>

typedef struct
{
  const uint8_t *Data;
  uint32_t SectorCount;
} Ramdisk;

static Ramdisk g_Ramdisk;
static FAT_Volume g_Volume;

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

bool FS_Initialize(uint32_t ramdiskAddress, uint32_t ramdiskSize)
{
  g_Ramdisk.Data = (const uint8_t *)ramdiskAddress;
  g_Ramdisk.SectorCount = ramdiskSize / FAT_SECTOR_SIZE;

  return FAT_Mount(&g_Volume, ReadSectors, &g_Ramdisk);
}

const FAT_Volume *FS_GetVolume(void)
{
  return &g_Volume;
}

bool FS_Open(const char *path, FAT_File *fileOut)
{
  return FAT_Open(&g_Volume, path, fileOut);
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
