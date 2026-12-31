#include "fat.h"
#include "fat_internal.h"
#include <core/memory.h>
#include <core/minmax.h>
#include <core/string.h>

#define END_OF_CHAIN 0x0FFFFFFF
#define FREE_CLUSTER 0

#define MAX_PATH 256
#define MAX_DEPTH MAX_PATH // of directories; more than any path can have
#define FIRST_YEAR 1980
#define LAST_YEAR 2107

#define INFO_FREE_COUNT_OFFSET 488 // followed by the next free cluster
#define INFO_HINTS_SIZE 8

// Where a directory entry is on the disk
typedef struct
{
  uint32_t Lba;
  uint32_t Offset;
} EntryLocation;

typedef struct
{
  FAT_DirectoryEntry Entry;
  EntryLocation Location;
  uint32_t FirstPosition; // in the directory, including its long file name
  uint32_t EndPosition;
} FoundEntry;

// ---- File allocation table ----

static bool WriteTableByte(FAT_Volume *volume, uint32_t offset, uint8_t value)
{
  uint32_t oldValue;
  if (!FAT_ReadTable(volume, offset, 1, &oldValue)) // loads the sector into the cache
  {
    return false;
  }
  if (oldValue == value)
  {
    return true;
  }

  volume->FatCache[offset % FAT_SECTOR_SIZE] = value;
  for (uint32_t i = 0; i < volume->FatCount; i++)
  {
    uint32_t lba = volume->CachedFatLba + i * volume->SectorsPerFat;
    if (!volume->WriteSectors(volume->Context, lba, 1, volume->FatCache))
    {
      return false;
    }
  }
  return true;
}

static bool SetNextCluster(FAT_Volume *volume, uint32_t cluster, uint32_t next)
{
  uint32_t offset = 0, size = 0, mask = 0;

  switch (volume->Type)
  {
  case FAT_TYPE_12:
    offset = cluster * 3 / 2;
    size = 2;
    mask = (cluster % 2 == 0) ? 0x0FFF : 0xFFF0;
    next = (cluster % 2 == 0) ? next : next << 4;
    break;

  case FAT_TYPE_16:
    offset = cluster * 2;
    size = 2;
    mask = 0xFFFF;
    break;

  case FAT_TYPE_32:
    offset = cluster * 4;
    size = 4;
    mask = 0x0FFFFFFF;
    break;
  }

  // the bits outside of the mask belong to another cluster, or are reserved
  uint32_t value;
  if (!FAT_ReadTable(volume, offset, size, &value))
  {
    return false;
  }
  value = (value & ~mask) | (next & mask);

  for (uint32_t i = 0; i < size; i++)
  {
    if (!WriteTableByte(volume, offset + i, (uint8_t)(value >> (8 * i))))
    {
      return false;
    }
  }
  return true;
}

static bool FreeChain(FAT_Volume *volume, uint32_t cluster)
{
  while (FAT_IsDataCluster(volume, cluster))
  {
    uint32_t next;
    if (!FAT_NextCluster(volume, cluster, &next) || !SetNextCluster(volume, cluster, FREE_CLUSTER))
    {
      return false;
    }
    cluster = next;
  }
  return true;
}

// Allocates a chain with a number of clusters; 0 clusters are represented by cluster 0
static FAT_Status AllocateChain(FAT_Volume *volume, uint32_t count, uint32_t *firstOut)
{
  uint32_t last = 0;
  *firstOut = 0;

  for (uint32_t cluster = FIRST_DATA_CLUSTER; count > 0; cluster++)
  {
    uint32_t next;
    FAT_Status status = FAT_OK;

    if (!FAT_IsDataCluster(volume, cluster))
    {
      status = FAT_ERROR_NO_SPACE;
    }
    else if (!FAT_NextCluster(volume, cluster, &next))
    {
      status = FAT_ERROR_IO;
    }
    else if (next != FREE_CLUSTER)
    {
      continue;
    }
    else if (!SetNextCluster(volume, cluster, END_OF_CHAIN) ||
             (last != 0 && !SetNextCluster(volume, last, cluster)))
    {
      status = FAT_ERROR_IO;
    }

    if (status != FAT_OK)
    {
      FreeChain(volume, *firstOut);
      return status;
    }

    if (last == 0)
    {
      *firstOut = cluster;
    }
    last = cluster;
    count--;
  }

  return FAT_OK;
}

// ---- Data ----

static uint32_t ClusterToLba(const FAT_Volume *volume, uint32_t cluster)
{
  return volume->DataLba + (cluster - FIRST_DATA_CLUSTER) * volume->SectorsPerCluster;
}

// Writes data to a chain which is long enough; the last cluster is filled with zeros
static bool WriteChain(FAT_Volume *volume, uint32_t cluster, const uint8_t *data, uint32_t size)
{
  while (FAT_IsDataCluster(volume, cluster))
  {
    for (uint32_t i = 0; i < volume->SectorsPerCluster; i++)
    {
      uint8_t sector[FAT_SECTOR_SIZE] = {0};
      uint32_t take = min(size, FAT_SECTOR_SIZE);
      if (take > 0) // data can be NULL
      {
        memcpy(sector, data, take);
        data += take;
        size -= take;
      }

      if (!volume->WriteSectors(volume->Context, ClusterToLba(volume, cluster) + i, 1, sector))
      {
        return false;
      }
    }

    if (!FAT_NextCluster(volume, cluster, &cluster))
    {
      return false;
    }
  }
  return true;
}

// ---- Directories ----

// Reads any entry, including the unused ones and the end marker
static bool ReadRawEntry(FAT_File *directory, FAT_DirectoryEntry *entryOut, EntryLocation *locationOut)
{
  uint32_t offset = directory->Position % FAT_SECTOR_SIZE;

  if (FAT_Read(directory, sizeof(*entryOut), entryOut) != sizeof(*entryOut))
  {
    return false;
  }

  *locationOut = (EntryLocation){directory->BufferedLba, offset};
  return true;
}

static bool WriteEntry(FAT_Volume *volume, EntryLocation location, const FAT_DirectoryEntry *entry)
{
  uint8_t sector[FAT_SECTOR_SIZE];

  if (!volume->ReadSectors(volume->Context, location.Lba, 1, sector))
  {
    return false;
  }
  memcpy(sector + location.Offset, entry, sizeof(*entry));
  return volume->WriteSectors(volume->Context, location.Lba, 1, sector);
}

static void SetEntryCluster(FAT_DirectoryEntry *entry, uint32_t cluster)
{
  entry->FirstClusterLow = cluster & 0xFFFF;
  entry->FirstClusterHigh = cluster >> 16;
}

static FAT_Timestamp GetTime(const FAT_Volume *volume)
{
  return (volume->GetTime != NULL) ? volume->GetTime() : FAT_EncodeTime(FIRST_YEAR, 1, 1, 0, 0, 0);
}

static void SetModified(FAT_DirectoryEntry *entry, FAT_Timestamp time)
{
  entry->ModifiedDate = time.Date;
  entry->ModifiedTime = time.Time;
  entry->AccessedDate = time.Date;
}

static void SetCreated(FAT_DirectoryEntry *entry, FAT_Timestamp time)
{
  entry->CreatedDate = time.Date;
  entry->CreatedTime = time.Time;
  SetModified(entry, time);
}

static bool FindEntry(FAT_File *directory, const uint8_t *shortName, FoundEntry *foundOut)
{
  uint32_t firstPosition = directory->Position;

  while (ReadRawEntry(directory, &foundOut->Entry, &foundOut->Location) &&
         foundOut->Entry.Name[0] != ENTRY_END)
  {
    if (FAT_IsUsedEntry(&foundOut->Entry) &&
        memcmp(foundOut->Entry.Name, shortName, SHORT_NAME_SIZE) == 0)
    {
      foundOut->FirstPosition = firstPosition;
      foundOut->EndPosition = directory->Position;
      return true;
    }

    // the parts of a long file name are right before the entry they belong to
    if (foundOut->Entry.Name[0] == ENTRY_DELETED || foundOut->Entry.Attributes != FAT_ATTRIBUTE_LFN)
    {
      firstPosition = directory->Position;
    }
  }

  return false;
}

// Finds an unused entry; makes the directory bigger if there isn't any
static FAT_Status FindFreeEntry(FAT_Volume *volume, uint32_t directoryCluster, EntryLocation *locationOut)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;
  FAT_OpenCluster(volume, directoryCluster, true, 0, &directory);

  while (ReadRawEntry(&directory, &entry, locationOut))
  {
    if (entry.Name[0] == ENTRY_END || entry.Name[0] == ENTRY_DELETED)
    {
      return FAT_OK;
    }
  }

  uint32_t last = directory.CurrentCluster;
  if (last == 0)
  {
    return FAT_ERROR_NO_SPACE; // the FAT12/16 root directory has a fixed size
  }

  uint32_t cluster;
  FAT_Status status = AllocateChain(volume, 1, &cluster);
  if (status != FAT_OK)
  {
    return status;
  }
  if (!WriteChain(volume, cluster, NULL, 0) || !SetNextCluster(volume, last, cluster))
  {
    FreeChain(volume, cluster);
    return FAT_ERROR_IO;
  }

  *locationOut = (EntryLocation){ClusterToLba(volume, cluster), 0};
  return FAT_OK;
}

static FAT_Status AddEntry(FAT_Volume *volume, uint32_t directoryCluster, const FAT_DirectoryEntry *entry)
{
  EntryLocation location;
  FAT_Status status = FindFreeEntry(volume, directoryCluster, &location);
  if (status != FAT_OK)
  {
    return status;
  }
  return WriteEntry(volume, location, entry) ? FAT_OK : FAT_ERROR_IO;
}

static FAT_Status AddNewEntry(FAT_Volume *volume, uint32_t directoryCluster, const uint8_t *shortName,
                              uint8_t attributes, uint32_t cluster, uint32_t size)
{
  FAT_DirectoryEntry entry = {
      .Attributes = attributes,
      .Size = size,
  };
  SetCreated(&entry, GetTime(volume));
  memcpy(entry.Name, shortName, SHORT_NAME_SIZE);
  SetEntryCluster(&entry, cluster);
  return AddEntry(volume, directoryCluster, &entry);
}

// Deletes the entries of a directory between two positions
static bool DeleteEntries(FAT_Volume *volume, uint32_t directoryCluster, uint32_t begin, uint32_t end)
{
  FAT_File directory;
  FAT_OpenCluster(volume, directoryCluster, true, 0, &directory);

  while (directory.Position < end)
  {
    FAT_DirectoryEntry entry;
    EntryLocation location;
    bool isPart = directory.Position >= begin;

    if (!ReadRawEntry(&directory, &entry, &location))
    {
      return false;
    }
    if (isPart)
    {
      entry.Name[0] = ENTRY_DELETED;
      if (!WriteEntry(volume, location, &entry))
      {
        return false;
      }
    }
  }
  return true;
}

static bool IsValidNewName(const char *name)
{
  for (const char *c = name; *c; c++)
  {
    if (*c <= ' ' || *c > '~' || strchr("\"*+,:;<=>?[\\]|", *c) != NULL)
    {
      return false;
    }
  }
  return name[0] != '\0' && name[0] != '.';
}

// Opens the directory which contains a path, and converts the last part of the path
static FAT_Status OpenParent(FAT_Volume *volume, const char *path,
                             FAT_File *directoryOut, uint8_t shortNameOut[SHORT_NAME_SIZE])
{
  char parent[MAX_PATH];
  const char *name = path;

  if (volume->WriteSectors == NULL)
  {
    return FAT_ERROR_READ_ONLY;
  }

  for (const char *c = path; *c; c++)
  {
    if (*c == '/')
    {
      name = c + 1;
    }
  }

  size_t parentLength = name - path;
  if (parentLength >= sizeof(parent) ||
      !IsValidNewName(name) || !FAT_ToShortName(name, strlen(name), shortNameOut))
  {
    return FAT_ERROR_INVALID_NAME;
  }

  memcpy(parent, path, parentLength);
  parent[parentLength] = '\0';

  if (!FAT_Open(volume, parent, directoryOut) || !directoryOut->IsDirectory)
  {
    return FAT_ERROR_NOT_FOUND;
  }
  return FAT_OK;
}

static bool IsEmptyDirectory(FAT_Volume *volume, uint32_t cluster)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;
  FAT_OpenCluster(volume, cluster, true, 0, &directory);

  while (FAT_ReadEntry(&directory, &entry))
  {
    if (entry.Name[0] != '.') // "." and ".."
    {
      return false;
    }
  }
  return true;
}

// The entry of a directory which refers to its parent
static bool FindParentEntry(FAT_Volume *volume, uint32_t cluster, FoundEntry *foundOut)
{
  uint8_t name[SHORT_NAME_SIZE];
  memset(name, ' ', SHORT_NAME_SIZE);
  memset(name, '.', 2);

  FAT_File directory;
  FAT_OpenCluster(volume, cluster, true, 0, &directory);
  return FindEntry(&directory, name, foundOut);
}

// Is a directory the same as another one, or somewhere inside of it?
static FAT_Status CheckIsOutside(FAT_Volume *volume, uint32_t cluster, uint32_t outerCluster)
{
  for (int depth = 0; depth < MAX_DEPTH; depth++)
  {
    FoundEntry parent;
    if (cluster == outerCluster)
    {
      return FAT_ERROR_INSIDE_ITSELF;
    }
    if (cluster == 0 || cluster == volume->RootCluster)
    {
      return FAT_OK;
    }
    if (!FindParentEntry(volume, cluster, &parent))
    {
      return FAT_ERROR_IO;
    }
    cluster = FAT_GetEntryCluster(volume, &parent.Entry);
  }
  return FAT_ERROR_IO; // the file system is damaged: this never ends
}

// ---- Public functions ----

FAT_Status FAT_EnableWrites(FAT_Volume *volume, FAT_WriteSectorsFn writeSectors)
{
  if (volume->Type == FAT_TYPE_32 && volume->InfoLba != 0)
  {
    // we don't keep the free space hints up to date, so mark them as unknown
    uint8_t sector[FAT_SECTOR_SIZE];
    if (!volume->ReadSectors(volume->Context, volume->InfoLba, 1, sector))
    {
      return FAT_ERROR_IO;
    }
    memset(sector + INFO_FREE_COUNT_OFFSET, 0xFF, INFO_HINTS_SIZE);
    if (!writeSectors(volume->Context, volume->InfoLba, 1, sector))
    {
      return FAT_ERROR_IO;
    }
  }

  volume->WriteSectors = writeSectors;
  return FAT_OK;
}

void FAT_SetClock(FAT_Volume *volume, FAT_GetTimeFn getTime)
{
  volume->GetTime = getTime;
}

FAT_Timestamp FAT_EncodeTime(int year, int month, int day, int hour, int minute, int second)
{
  // a broken clock must not write dates which don't exist
  year = max(min(year, LAST_YEAR), FIRST_YEAR);
  month = max(min(month, 12), 1);
  day = max(min(day, 31), 1);
  hour = max(min(hour, 23), 0);
  minute = max(min(minute, 59), 0);
  second = max(min(second, 59), 0);
  return (FAT_Timestamp){
      .Date = (uint16_t)((year - FIRST_YEAR) << 9 | month << 5 | day),
      .Time = (uint16_t)(hour << 11 | minute << 5 | second / 2),
  };
}

bool FAT_CountFreeClusters(FAT_Volume *volume, uint32_t *countOut)
{
  uint32_t count = 0;
  for (uint32_t i = 0; i < volume->ClusterCount; i++)
  {
    uint32_t next;
    if (!FAT_NextCluster(volume, FIRST_DATA_CLUSTER + i, &next))
    {
      return false;
    }
    count += (next == FREE_CLUSTER);
  }
  *countOut = count;
  return true;
}

FAT_Status FAT_WriteFile(FAT_Volume *volume, const char *path, const void *data, uint32_t size)
{
  FAT_File directory;
  FoundEntry found;
  uint8_t shortName[SHORT_NAME_SIZE];

  FAT_Status status = OpenParent(volume, path, &directory, shortName);
  if (status != FAT_OK)
  {
    return status;
  }

  uint32_t directoryCluster = directory.CurrentCluster;
  bool exists = FindEntry(&directory, shortName, &found);
  if (exists && (found.Entry.Attributes & FAT_ATTRIBUTE_DIRECTORY))
  {
    return FAT_ERROR_IS_DIRECTORY;
  }

  // write the new contents before touching the old ones
  uint32_t clusterSize = volume->SectorsPerCluster * FAT_SECTOR_SIZE;
  uint32_t cluster;
  status = AllocateChain(volume, size / clusterSize + (size % clusterSize != 0), &cluster);
  if (status != FAT_OK)
  {
    return status;
  }

  if (!WriteChain(volume, cluster, (const uint8_t *)data, size))
  {
    status = FAT_ERROR_IO;
  }
  else if (exists)
  {
    uint32_t oldCluster = FAT_GetEntryCluster(volume, &found.Entry);
    SetEntryCluster(&found.Entry, cluster);
    SetModified(&found.Entry, GetTime(volume));
    found.Entry.Size = size;

    if (WriteEntry(volume, found.Location, &found.Entry))
    {
      return FreeChain(volume, oldCluster) ? FAT_OK : FAT_ERROR_IO;
    }
    status = FAT_ERROR_IO;
  }
  else
  {
    status = AddNewEntry(volume, directoryCluster, shortName, FAT_ATTRIBUTE_ARCHIVE, cluster, size);
  }

  if (status != FAT_OK)
  {
    FreeChain(volume, cluster);
  }
  return status;
}

FAT_Status FAT_CreateDirectory(FAT_Volume *volume, const char *path)
{
  FAT_File directory;
  FoundEntry found;
  uint8_t shortName[SHORT_NAME_SIZE];

  FAT_Status status = OpenParent(volume, path, &directory, shortName);
  if (status != FAT_OK)
  {
    return status;
  }

  uint32_t parentCluster = directory.CurrentCluster;
  if (FindEntry(&directory, shortName, &found))
  {
    return FAT_ERROR_EXISTS;
  }

  uint32_t cluster;
  status = AllocateChain(volume, 1, &cluster);
  if (status != FAT_OK)
  {
    return status;
  }

  // every directory contains itself and its parent
  FAT_DirectoryEntry entries[2];
  memset(entries, 0, sizeof(entries));
  for (int i = 0; i < 2; i++)
  {
    memset(entries[i].Name, ' ', SHORT_NAME_SIZE);
    memset(entries[i].Name, '.', i + 1);
    entries[i].Attributes = FAT_ATTRIBUTE_DIRECTORY;
    SetCreated(&entries[i], GetTime(volume));
  }
  SetEntryCluster(&entries[0], cluster);
  SetEntryCluster(&entries[1], (parentCluster == volume->RootCluster) ? 0 : parentCluster);

  if (WriteChain(volume, cluster, (const uint8_t *)entries, sizeof(entries)))
  {
    status = AddNewEntry(volume, parentCluster, shortName, FAT_ATTRIBUTE_DIRECTORY, cluster, 0);
  }
  else
  {
    status = FAT_ERROR_IO;
  }

  if (status != FAT_OK)
  {
    FreeChain(volume, cluster);
  }
  return status;
}

FAT_Status FAT_Remove(FAT_Volume *volume, const char *path)
{
  FAT_File directory;
  FoundEntry found;
  uint8_t shortName[SHORT_NAME_SIZE];

  FAT_Status status = OpenParent(volume, path, &directory, shortName);
  if (status != FAT_OK)
  {
    return status;
  }

  uint32_t directoryCluster = directory.CurrentCluster;
  if (!FindEntry(&directory, shortName, &found))
  {
    return FAT_ERROR_NOT_FOUND;
  }

  uint32_t cluster = FAT_GetEntryCluster(volume, &found.Entry);
  if ((found.Entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) && !IsEmptyDirectory(volume, cluster))
  {
    return FAT_ERROR_NOT_EMPTY;
  }

  // delete the entry and the ones with its long file name
  if (!DeleteEntries(volume, directoryCluster, found.FirstPosition, found.EndPosition))
  {
    return FAT_ERROR_IO;
  }
  return FreeChain(volume, cluster) ? FAT_OK : FAT_ERROR_IO;
}

FAT_Status FAT_Rename(FAT_Volume *volume, const char *path, const char *newPath)
{
  FAT_File directory;
  FoundEntry found, other;
  uint8_t shortName[SHORT_NAME_SIZE];

  FAT_Status status = OpenParent(volume, path, &directory, shortName);
  if (status != FAT_OK)
  {
    return status;
  }
  uint32_t oldParent = directory.CurrentCluster;
  if (!FindEntry(&directory, shortName, &found))
  {
    return FAT_ERROR_NOT_FOUND;
  }

  status = OpenParent(volume, newPath, &directory, shortName);
  if (status != FAT_OK)
  {
    return status;
  }
  uint32_t newParent = directory.CurrentCluster;
  if (FindEntry(&directory, shortName, &other))
  {
    bool isSame = other.Location.Lba == found.Location.Lba && other.Location.Offset == found.Location.Offset;
    return isSame ? FAT_OK : FAT_ERROR_EXISTS;
  }

  FAT_DirectoryEntry entry = found.Entry;
  memcpy(entry.Name, shortName, SHORT_NAME_SIZE);

  if (newParent == oldParent)
  {
    // only one sector changes; then its old long file name isn't needed anymore
    if (!WriteEntry(volume, found.Location, &entry) ||
        !DeleteEntries(volume, oldParent, found.FirstPosition, found.EndPosition - sizeof(entry)))
    {
      return FAT_ERROR_IO;
    }
    return FAT_OK;
  }

  bool isDirectory = (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY) != 0;
  uint32_t cluster = FAT_GetEntryCluster(volume, &entry);
  if (isDirectory)
  {
    status = CheckIsOutside(volume, newParent, cluster);
    if (status != FAT_OK)
    {
      return status;
    }
    if (!FindParentEntry(volume, cluster, &other))
    {
      return FAT_ERROR_IO;
    }
  }

  // Add it to the new directory before deleting it from the old one: if the power goes off
  // in the middle, it is in both, but it isn't lost
  status = AddEntry(volume, newParent, &entry);
  if (status != FAT_OK)
  {
    return status;
  }
  if (isDirectory)
  {
    SetEntryCluster(&other.Entry, (newParent == volume->RootCluster) ? 0 : newParent);
    if (!WriteEntry(volume, other.Location, &other.Entry))
    {
      return FAT_ERROR_IO;
    }
  }
  return DeleteEntries(volume, oldParent, found.FirstPosition, found.EndPosition) ? FAT_OK : FAT_ERROR_IO;
}
