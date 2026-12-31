#include "tree.h"
#include <core/minmax.h>
#include <core/memory.h>
#include <core/string.h>
#include <mm/heap.h>
#include <stdio.h>

#define MAX_NUMBER 99
#define MAX_BASE 8 // characters of a name before the dot

bool TREE_FindFreePath(const char *directory, const char *name, char pathOut[FS_MAX_PATH])
{
  FAT_File file;
  const char *extension = strrchr(name, '.');
  extension = (extension != NULL) ? extension : name + strlen(name);

  for (int number = 1; number <= MAX_NUMBER; number++)
  {
    char newName[FAT_NAME_SIZE], suffix[4] = "";
    if (number > 1)
    {
      snprintf(suffix, sizeof(suffix), "%d", number);
    }

    // cut the name if there isn't enough space for the number
    int length = min((int)(extension - name), MAX_BASE - (int)strlen(suffix));
    memcpy(newName, name, length);
    snprintf(&newName[length], sizeof(newName) - length, "%s%s", suffix, extension);

    if (!FS_ResolvePath(directory, newName, pathOut))
    {
      return false;
    }
    if (!FS_Open(pathOut, &file))
    {
      return true;
    }
  }
  return false;
}

// Reads the next entry, except "." and ".."
static bool ReadEntry(FAT_File *directory, FAT_DirectoryEntry *entryOut)
{
  while (FAT_ReadEntry(directory, entryOut))
  {
    if (entryOut->Name[0] != '.')
    {
      return true;
    }
  }
  return false;
}

// ---- Copying ----

static FAT_Status CopyFile(FAT_File *file, const char *newPath)
{
  void *data = kmalloc(file->Size + 1); // never 0
  if (data == NULL)
  {
    return FAT_ERROR_NO_MEMORY;
  }

  FAT_Status status = FAT_ERROR_IO;
  if (FAT_Read(file, file->Size, data) == file->Size)
  {
    status = FS_WriteFile(newPath, data, file->Size);
  }
  kfree(data);
  return status;
}

// What each level of directories needs. It would be too much for the stack.
typedef struct
{
  FAT_File File;
  FAT_DirectoryEntry Entry;
  char Name[FAT_NAME_SIZE];
  char Path[FS_MAX_PATH], NewPath[FS_MAX_PATH]; // of what is in the directory
} CopyLevel;

static FAT_Status Copy(const char *path, const char *newPath)
{
  CopyLevel *level = kmalloc(sizeof(CopyLevel));
  FAT_Status status = FAT_OK;

  if (level == NULL)
  {
    return FAT_ERROR_NO_MEMORY;
  }
  if (!FS_Open(path, &level->File))
  {
    status = FAT_ERROR_NOT_FOUND;
  }
  else if (!level->File.IsDirectory)
  {
    status = CopyFile(&level->File, newPath);
  }
  else
  {
    status = FS_CreateDirectory(newPath);
    while (status == FAT_OK && ReadEntry(&level->File, &level->Entry))
    {
      FAT_GetEntryName(&level->Entry, level->Name);
      if (!FS_ResolvePath(path, level->Name, level->Path) || !FS_ResolvePath(newPath, level->Name, level->NewPath))
      {
        status = FAT_ERROR_INVALID_NAME;
        break;
      }
      status = Copy(level->Path, level->NewPath);
    }
  }
  kfree(level);
  return status;
}

FAT_Status TREE_Copy(const char *path, const char *newPath)
{
  FAT_File file;
  size_t length = strlen(path);

  if (FS_Open(newPath, &file))
  {
    return FAT_ERROR_EXISTS;
  }
  if (length == 1 || // the root directory contains everything
      (strlen(newPath) > length && memcmp(path, newPath, length) == 0 && newPath[length] == '/'))
  {
    return FAT_ERROR_INSIDE_ITSELF; // it would never end
  }

  FAT_Status status = Copy(path, newPath);
  if (status != FAT_OK)
  {
    TREE_Remove(newPath);
  }
  return status;
}

// ---- Deleting ----

// Without recursion: it always goes to the first thing in the directory, until there is
// something that can be deleted, and starts again
FAT_Status TREE_Remove(const char *path)
{
  char current[FS_MAX_PATH], next[FS_MAX_PATH], name[FAT_NAME_SIZE];
  size_t length = strlen(path);
  strcpy(current, path);

  for (;;)
  {
    FAT_File file;
    FAT_DirectoryEntry entry;
    if (!FS_Open(current, &file))
    {
      return FAT_ERROR_NOT_FOUND;
    }
    if (file.IsDirectory && ReadEntry(&file, &entry))
    {
      FAT_GetEntryName(&entry, name);
      if (!FS_ResolvePath(current, name, next))
      {
        return FAT_ERROR_INVALID_NAME;
      }
      strcpy(current, next);
      continue;
    }

    FAT_Status status = FS_Remove(current);
    if (status != FAT_OK || strlen(current) <= length)
    {
      return status;
    }
    *strrchr(current, '/') = '\0';
  }
}
