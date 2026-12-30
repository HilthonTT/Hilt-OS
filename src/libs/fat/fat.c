#include "fat.h"
#include <core/ctype.h>
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>
#include <stddef.h>

#define NO_SECTOR 0xFFFFFFFF
#define FIRST_DATA_CLUSTER 2
#define SHORT_NAME_BASE 8
#define SHORT_NAME_EXTENSION 3
#define SHORT_NAME_SIZE (SHORT_NAME_BASE + SHORT_NAME_EXTENSION)

#define ENTRY_END 0x00     // no more entries in this directory
#define ENTRY_DELETED 0xE5 // unused entry

typedef struct
{
  uint8_t BootJumpInstruction[3];
  uint8_t OemIdentifier[8];
  uint16_t BytesPerSector;
  uint8_t SectorsPerCluster;
  uint16_t ReservedSectors;
  uint8_t FatCount;
  uint16_t DirEntryCount;
  uint16_t TotalSectors;
  uint8_t MediaDescriptorType;
  uint16_t SectorsPerFat;
  uint16_t SectorsPerTrack;
  uint16_t Heads;
  uint32_t HiddenSectors;
  uint32_t LargeSectorCount;

  // FAT32 only; the FAT12/16 extended boot record isn't needed
  uint32_t SectorsPerFat32;
  uint16_t Flags;
  uint16_t Version;
  uint32_t RootDirectoryCluster;
} __attribute__((packed)) FAT_BootSector;

bool FAT_Mount(FAT_Volume *volume, FAT_ReadSectorsFn readSectors, void *readContext)
{
  memset(volume, 0, sizeof(*volume));
  volume->ReadSectors = readSectors;
  volume->ReadContext = readContext;
  volume->CachedFatLba = NO_SECTOR;

  // borrow the FAT cache to read the boot sector
  if (!readSectors(readContext, 0, 1, volume->FatCache))
  {
    return false;
  }

  FAT_BootSector bootSector;
  memcpy(&bootSector, volume->FatCache, sizeof(bootSector));

  if (bootSector.BytesPerSector != FAT_SECTOR_SIZE ||
      bootSector.SectorsPerCluster == 0 ||
      bootSector.ReservedSectors == 0 ||
      bootSector.FatCount == 0)
  {
    return false;
  }

  uint32_t sectorsPerFat = bootSector.SectorsPerFat ? bootSector.SectorsPerFat : bootSector.SectorsPerFat32;

  volume->SectorsPerCluster = bootSector.SectorsPerCluster;
  volume->TotalSectors = bootSector.TotalSectors ? bootSector.TotalSectors : bootSector.LargeSectorCount;
  volume->FatLba = bootSector.ReservedSectors;
  volume->RootDirLba = volume->FatLba + sectorsPerFat * bootSector.FatCount;
  volume->RootDirSectors = (bootSector.DirEntryCount * sizeof(FAT_DirectoryEntry) + FAT_SECTOR_SIZE - 1) / FAT_SECTOR_SIZE;
  volume->DataLba = volume->RootDirLba + volume->RootDirSectors;

  if (sectorsPerFat == 0 || volume->TotalSectors <= volume->DataLba)
  {
    return false;
  }

  // the number of clusters is what defines the FAT type
  volume->ClusterCount = (volume->TotalSectors - volume->DataLba) / volume->SectorsPerCluster;
  if (volume->ClusterCount < 4085)
  {
    volume->Type = FAT_TYPE_12;
  }
  else if (volume->ClusterCount < 65525)
  {
    volume->Type = FAT_TYPE_16;
  }
  else
  {
    volume->Type = FAT_TYPE_32;
    volume->RootCluster = bootSector.RootDirectoryCluster;
  }

  return true;
}

// Reads a little endian value from the file allocation table. FAT12 entries can
// straddle two sectors, which is why this goes byte by byte.
static bool FAT_ReadTable(FAT_Volume *volume, uint32_t offset, uint32_t size, uint32_t *valueOut)
{
  uint32_t value = 0;

  for (uint32_t i = 0; i < size; i++)
  {
    uint32_t lba = volume->FatLba + (offset + i) / FAT_SECTOR_SIZE;
    if (lba != volume->CachedFatLba)
    {
      volume->CachedFatLba = NO_SECTOR; // the cache is garbage if the read fails
      if (!volume->ReadSectors(volume->ReadContext, lba, 1, volume->FatCache))
      {
        return false;
      }
      volume->CachedFatLba = lba;
    }

    value |= (uint32_t)volume->FatCache[(offset + i) % FAT_SECTOR_SIZE] << (8 * i);
  }

  *valueOut = value;
  return true;
}

static bool FAT_IsDataCluster(const FAT_Volume *volume, uint32_t cluster)
{
  // everything else is an end of chain, bad or free cluster marker
  return cluster >= FIRST_DATA_CLUSTER && cluster - FIRST_DATA_CLUSTER < volume->ClusterCount;
}

static bool FAT_NextCluster(FAT_Volume *volume, uint32_t cluster, uint32_t *nextOut)
{
  uint32_t value;

  switch (volume->Type)
  {
  case FAT_TYPE_12:
    if (!FAT_ReadTable(volume, cluster * 3 / 2, 2, &value))
    {
      return false;
    }
    *nextOut = (cluster % 2 == 0) ? (value & 0x0FFF) : (value >> 4);
    return true;

  case FAT_TYPE_16:
    return FAT_ReadTable(volume, cluster * 2, 2, nextOut);

  case FAT_TYPE_32:
    if (!FAT_ReadTable(volume, cluster * 4, 4, &value))
    {
      return false;
    }
    *nextOut = value & 0x0FFFFFFF; // the upper 4 bits are reserved
    return true;
  }

  return false;
}

// Finds the disk sector which contains the current position
static bool FAT_LocateSector(FAT_File *file, uint32_t *lbaOut)
{
  FAT_Volume *volume = file->Volume;
  uint32_t sector = file->Position / FAT_SECTOR_SIZE;

  if (file->IsDirectory && file->CurrentCluster == 0)
  {
    *lbaOut = volume->RootDirLba + sector;
    return sector < volume->RootDirSectors;
  }

  uint32_t clusterIndex = sector / volume->SectorsPerCluster;
  if (clusterIndex >= volume->ClusterCount)
  {
    return false; // longer than the disk: the chain is corrupted and loops
  }

  while (file->CurrentClusterIndex < clusterIndex)
  {
    uint32_t next;
    if (!FAT_IsDataCluster(volume, file->CurrentCluster) ||
        !FAT_NextCluster(volume, file->CurrentCluster, &next) ||
        !FAT_IsDataCluster(volume, next))
    {
      return false;
    }
    file->CurrentCluster = next;
    file->CurrentClusterIndex++;
  }

  if (!FAT_IsDataCluster(volume, file->CurrentCluster))
  {
    return false;
  }

  *lbaOut = volume->DataLba +
            (file->CurrentCluster - FIRST_DATA_CLUSTER) * volume->SectorsPerCluster +
            sector % volume->SectorsPerCluster;
  return true;
}

static void FAT_OpenCluster(FAT_Volume *volume, uint32_t cluster, bool isDirectory, uint32_t size, FAT_File *fileOut)
{
  // ".." entries use cluster 0 to refer to the root directory
  if (isDirectory && cluster == 0)
  {
    cluster = volume->RootCluster;
  }

  fileOut->Volume = volume;
  fileOut->IsDirectory = isDirectory;
  fileOut->Position = 0;
  fileOut->Size = size;
  fileOut->CurrentCluster = cluster;
  fileOut->CurrentClusterIndex = 0;
  fileOut->BufferedLba = NO_SECTOR;
}

uint32_t FAT_Read(FAT_File *file, uint32_t byteCount, void *dataOut)
{
  FAT_Volume *volume = file->Volume;
  uint8_t *u8DataOut = (uint8_t *)dataOut;

  // don't read past the end of the file; directories end with their cluster chain
  if (!file->IsDirectory)
  {
    byteCount = min(byteCount, file->Size - file->Position);
  }

  while (byteCount > 0)
  {
    uint32_t lba;
    if (!FAT_LocateSector(file, &lba))
    {
      break;
    }

    uint32_t offset = file->Position % FAT_SECTOR_SIZE;
    uint32_t take = min(byteCount, FAT_SECTOR_SIZE - offset);

    if (take == FAT_SECTOR_SIZE)
    {
      // whole sectors can go straight to the caller, up to the end of the cluster
      uint32_t sectorInCluster = file->Position / FAT_SECTOR_SIZE % volume->SectorsPerCluster;
      uint32_t count = min(byteCount / FAT_SECTOR_SIZE, volume->SectorsPerCluster - sectorInCluster);
      if (file->IsDirectory)
      {
        count = 1; // the FAT12/16 root directory isn't made of clusters
      }

      if (!volume->ReadSectors(volume->ReadContext, lba, count, u8DataOut))
      {
        break;
      }
      take = count * FAT_SECTOR_SIZE;
    }
    else
    {
      if (lba != file->BufferedLba)
      {
        file->BufferedLba = NO_SECTOR;
        if (!volume->ReadSectors(volume->ReadContext, lba, 1, file->Buffer))
        {
          break;
        }
        file->BufferedLba = lba;
      }
      memcpy(u8DataOut, file->Buffer + offset, take);
    }

    u8DataOut += take;
    file->Position += take;
    byteCount -= take;
  }

  return u8DataOut - (uint8_t *)dataOut;
}

bool FAT_ReadEntry(FAT_File *directory, FAT_DirectoryEntry *entryOut)
{
  if (!directory->IsDirectory)
  {
    return false;
  }

  while (FAT_Read(directory, sizeof(*entryOut), entryOut) == sizeof(*entryOut))
  {
    if (entryOut->Name[0] == ENTRY_END)
    {
      directory->Position -= sizeof(*entryOut); // stay at the end
      return false;
    }

    // this also skips long file name entries, which have the volume ID bit set
    if (entryOut->Name[0] != ENTRY_DELETED && !(entryOut->Attributes & FAT_ATTRIBUTE_VOLUME_ID))
    {
      return true;
    }
  }

  return false;
}

void FAT_GetEntryName(const FAT_DirectoryEntry *entry, char nameOut[FAT_NAME_SIZE])
{
  int length = 0;

  for (int i = 0; i < SHORT_NAME_SIZE; i++)
  {
    if (entry->Name[i] == ' ')
    {
      continue;
    }
    if (i == SHORT_NAME_BASE)
    {
      nameOut[length++] = '.';
    }
    nameOut[length++] = tolower(entry->Name[i]);
  }

  nameOut[length] = '\0';
}

// Converts "kernel.bin" to "KERNEL  BIN"; false if it isn't a valid 8.3 name
static bool FAT_ToShortName(const char *name, size_t length, uint8_t shortNameOut[SHORT_NAME_SIZE])
{
  memset(shortNameOut, ' ', SHORT_NAME_SIZE);

  // "." and ".." are stored as they are
  if ((length == 1 || length == 2) && name[0] == '.' && name[length - 1] == '.')
  {
    memcpy(shortNameOut, name, length);
    return true;
  }

  size_t pos = 0;
  size_t limit = SHORT_NAME_BASE;

  for (size_t i = 0; i < length; i++)
  {
    if (name[i] == '.')
    {
      if (i == 0 || limit == SHORT_NAME_SIZE)
      {
        return false; // no base name, or more than one dot
      }
      pos = SHORT_NAME_BASE;
      limit = SHORT_NAME_SIZE;
    }
    else if (pos < limit)
    {
      shortNameOut[pos++] = toupper(name[i]);
    }
    else
    {
      return false; // too long
    }
  }

  return true;
}

static bool FAT_FindEntry(FAT_File *directory, const uint8_t *shortName, FAT_DirectoryEntry *entryOut)
{
  while (FAT_ReadEntry(directory, entryOut))
  {
    if (memcmp(shortName, entryOut->Name, SHORT_NAME_SIZE) == 0)
    {
      return true;
    }
  }

  return false;
}

bool FAT_Open(FAT_Volume *volume, const char *path, FAT_File *fileOut)
{
  FAT_OpenCluster(volume, 0, true, 0, fileOut);

  while (*path)
  {
    // extract next file name from path
    const char *end = strchr(path, '/');
    size_t length = (end != NULL) ? (size_t)(end - path) : strlen(path);

    if (length > 0) // ignore leading, trailing and repeated slashes
    {
      uint8_t shortName[SHORT_NAME_SIZE];
      FAT_DirectoryEntry entry;

      if (!fileOut->IsDirectory ||
          !FAT_ToShortName(path, length, shortName) ||
          !FAT_FindEntry(fileOut, shortName, &entry))
      {
        return false;
      }

      uint32_t cluster = entry.FirstClusterLow;
      if (volume->Type == FAT_TYPE_32)
      {
        cluster |= (uint32_t)entry.FirstClusterHigh << 16;
      }
      FAT_OpenCluster(volume, cluster, (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) != 0, entry.Size, fileOut);
    }

    path += length;
    if (*path == '/')
    {
      path++;
    }
  }

  return true;
}
