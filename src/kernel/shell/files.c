#include "files.h"
#include <core/ctype.h>
#include <core/memory.h>
#include <core/string.h>
#include <fs/tree.h>
#include <mm/heap.h>
#include <stdio.h>

#define MAX_TREE_DEPTH 8

static char g_CurrentDirectory[FS_MAX_PATH] = "/";

const char *FILES_GetCurrentDirectory(void)
{
  return g_CurrentDirectory;
}

void FILES_CheckCurrentDirectory(void)
{
  FAT_File file;
  char parent[FS_MAX_PATH];
  bool isMissing = false;

  // the root directory always exists
  while (strcmp(g_CurrentDirectory, "/") != 0 && (!FS_Open(g_CurrentDirectory, &file) || !file.IsDirectory))
  {
    isMissing = true;
    FS_ResolvePath(g_CurrentDirectory, "..", parent);
    strcpy(g_CurrentDirectory, parent);
  }
  if (isMissing)
  {
    eprintf("The current directory doesn't exist anymore. This is %s\n", g_CurrentDirectory);
  }
}

bool FILES_Resolve(const char *path, char resolvedOut[FS_MAX_PATH])
{
  if (!FS_ResolvePath(g_CurrentDirectory, path, resolvedOut))
  {
    eprintf("%s: the path is too long\n", path);
    return false;
  }

  for (char *c = resolvedOut; *c; c++)
  {
    *c = tolower(*c);
  }
  return true;
}

bool FILES_Open(const char *path, FAT_File *fileOut)
{
  char resolved[FS_MAX_PATH];

  if (!FILES_Resolve(path, resolved))
  {
    return false;
  }
  if (!FS_Open(resolved, fileOut))
  {
    eprintf("%s: no such file or directory\n", path);
    return false;
  }
  return true;
}

bool FILES_OpenRegular(const char *path, FAT_File *fileOut)
{
  if (!FILES_Open(path, fileOut))
  {
    return false;
  }
  if (fileOut->IsDirectory)
  {
    eprintf("%s: is a directory\n", path);
    return false;
  }
  return true;
}

bool FILES_OpenDirectory(const char *path, FAT_File *fileOut)
{
  if (!FILES_Open(path, fileOut))
  {
    return false;
  }
  if (!fileOut->IsDirectory)
  {
    eprintf("%s: not a directory\n", path);
    return false;
  }
  return true;
}

static bool CheckStatus(const char *path, FAT_Status status)
{
  if (status != FAT_OK)
  {
    eprintf("%s: %s\n", path, FS_GetErrorMessage(status));
  }
  return status == FAT_OK;
}

// Reads a whole file, and leaves some more space after it. The result must be
// freed; it is NULL if it fails.
static char *ReadWholeFile(const char *path, FAT_File *file, size_t extraSpace)
{
  char *data = kmalloc(file->Size + extraSpace + 1); // never 0

  if (data == NULL)
  {
    eprintf("%s: not enough memory\n", path);
    return NULL;
  }
  if (FAT_Read(file, file->Size, data) != file->Size)
  {
    eprintf("%s: read error\n", path);
    kfree(data);
    return NULL;
  }
  return data;
}

bool FILES_Write(const char *path, const char *data, size_t size, bool append)
{
  char resolved[FS_MAX_PATH];
  FAT_File file;

  if (!FILES_Resolve(path, resolved))
  {
    return false;
  }
  if (!append || !FS_Open(resolved, &file) || file.IsDirectory)
  {
    return CheckStatus(path, FS_WriteFile(resolved, data, size));
  }

  char *contents = ReadWholeFile(path, &file, size);
  if (contents == NULL)
  {
    return false;
  }
  memcpy(contents + file.Size, data, size);
  bool result = CheckStatus(path, FS_WriteFile(resolved, contents, file.Size + size));
  kfree(contents);
  return result;
}

// Reads the next entry, except "." and ".."
static bool ReadVisibleEntry(FAT_File *directory, FAT_DirectoryEntry *entryOut)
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

// When it was modified
static void PrintDate(const FAT_DirectoryEntry *entry)
{
  uint16_t date = entry->ModifiedDate, time = entry->ModifiedTime;
  cprintf(COLOR_MUTED, "  %04u-%02u-%02u %02u:%02u\n", 1980u + (date >> 9), date >> 5 & 0x0Fu, date & 0x1Fu,
          (unsigned)time >> 11, time >> 5 & 0x3Fu);
}

void FILES_ls(int argc, char **argv)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;

  if (!FILES_OpenDirectory((argc > 1) ? argv[1] : ".", &directory))
  {
    return;
  }

  while (ReadVisibleEntry(&directory, &entry))
  {
    char name[FAT_NAME_SIZE];
    FAT_GetEntryName(&entry, name);

    if (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY)
    {
      cprintf(COLOR_ACCENT, "  %s/\n", name);
    }
    else
    {
      printf("  %-14s", name);
      cprintf(COLOR_MUTED, "%8lu bytes", entry.Size);
      PrintDate(&entry);
    }
  }
}

static void PrintTree(const char *path, int depth)
{
  FAT_File directory;
  FAT_DirectoryEntry entry;

  if (!FS_Open(path, &directory))
  {
    return;
  }

  while (ReadVisibleEntry(&directory, &entry))
  {
    char name[FAT_NAME_SIZE];
    FAT_GetEntryName(&entry, name);

    for (int i = 0; i < depth; i++)
    {
      printf("  ");
    }
    if (!(entry.Attributes & FAT_ATTRIBUTE_DIRECTORY))
    {
      printf("%s\n", name);
      continue;
    }

    cprintf(COLOR_ACCENT, "%s/\n", name);

    char childPath[FS_MAX_PATH];
    if (depth < MAX_TREE_DEPTH && FS_ResolvePath(path, name, childPath))
    {
      PrintTree(childPath, depth + 1);
    }
  }
}

void FILES_tree(int argc, char **argv)
{
  const char *path = (argc > 1) ? argv[1] : ".";
  char resolved[FS_MAX_PATH];
  FAT_File directory;

  if (FILES_OpenDirectory(path, &directory) && FILES_Resolve(path, resolved))
  {
    cprintf(COLOR_ACCENT, "%s\n", resolved);
    PrintTree(resolved, 1);
  }
}

void FILES_cd(int argc, char **argv)
{
  const char *path = (argc > 1) ? argv[1] : "/";
  char resolved[FS_MAX_PATH];
  FAT_File directory;

  if (FILES_OpenDirectory(path, &directory) && FILES_Resolve(path, resolved))
  {
    strcpy(g_CurrentDirectory, resolved);
  }
}

void FILES_pwd(int argc, char **argv)
{
  (void)argc, (void)argv;
  printf("%s\n", g_CurrentDirectory);
}

void FILES_cat(int argc, char **argv)
{
  for (int i = 1; i < argc; i++)
  {
    FAT_File file;
    char buffer[FAT_SECTOR_SIZE];
    uint32_t read;

    if (!FILES_OpenRegular(argv[i], &file))
    {
      continue;
    }

    while ((read = FAT_Read(&file, sizeof(buffer), buffer)) > 0)
    {
      for (uint32_t j = 0; j < read; j++)
      {
        putc(buffer[j]);
      }
    }
  }
}

void FILES_hexdump(int argc, char **argv)
{
  (void)argc;
  FAT_File file;
  uint8_t line[16];
  uint32_t offset = 0;
  uint32_t read;

  if (!FILES_OpenRegular(argv[1], &file))
  {
    return;
  }

  while ((read = FAT_Read(&file, sizeof(line), line)) > 0)
  {
    cprintf(COLOR_MUTED, "%08lx ", offset);

    for (uint32_t i = 0; i < sizeof(line); i++)
    {
      if (i < read)
      {
        printf(" %02x", line[i]);
      }
      else
      {
        printf("   ");
      }
    }

    char text[sizeof(line) + 1] = "";
    for (uint32_t i = 0; i < read; i++)
    {
      text[i] = isprint(line[i]) ? line[i] : '.';
    }
    cprintf(COLOR_ACCENT, "  %s\n", text);
    offset += read;
  }
}

void FILES_touch(int argc, char **argv)
{
  for (int i = 1; i < argc; i++)
  {
    FILES_Write(argv[i], "", 0, true); // appending nothing keeps the contents
  }
}

void FILES_mkdir(int argc, char **argv)
{
  char resolved[FS_MAX_PATH];

  for (int i = 1; i < argc; i++)
  {
    if (FILES_Resolve(argv[i], resolved))
    {
      CheckStatus(argv[i], FS_CreateDirectory(resolved));
    }
  }
}

// Is the current directory this one, or inside of it?
static bool ContainsCurrentDirectory(const char *path)
{
  size_t length = strlen(path);
  if (strcmp(path, "/") == 0)
  {
    return true;
  }
  return strlen(g_CurrentDirectory) >= length && memcmp(g_CurrentDirectory, path, length) == 0 &&
         (g_CurrentDirectory[length] == '\0' || g_CurrentDirectory[length] == '/');
}

static bool IsRecursive(int argc, char **argv)
{
  return argc > 1 && strcmp(argv[1], "-r") == 0;
}

void FILES_rm(int argc, char **argv)
{
  char resolved[FS_MAX_PATH];
  bool isRecursive = IsRecursive(argc, argv);

  if (isRecursive && argc < 3)
  {
    eprintf("Usage: rm -r <path>...\n");
    return;
  }
  for (int i = isRecursive ? 2 : 1; i < argc; i++)
  {
    if (!FILES_Resolve(argv[i], resolved))
    {
      continue;
    }
    if (strcmp(resolved, g_CurrentDirectory) == 0)
    {
      eprintf("%s: is the current directory\n", argv[i]);
      continue;
    }
    if (isRecursive && ContainsCurrentDirectory(resolved))
    {
      eprintf("%s: the current directory is in it\n", argv[i]);
      continue;
    }
    CheckStatus(argv[i], isRecursive ? TREE_Remove(resolved) : FS_Remove(resolved));
  }
}

static const char *GetFileName(const char *path)
{
  const char *name = path;
  for (const char *c = path; *c; c++)
  {
    if (*c == '/')
    {
      name = c + 1;
    }
  }
  return name;
}

// Gives the absolute paths for cp and mv. The destination can be a directory, which keeps
// the name of the file.
static bool ResolveBoth(char **argv, char source[FS_MAX_PATH], char destination[FS_MAX_PATH])
{
  FAT_File file;
  if (!FILES_Open(argv[1], &file) || !FILES_Resolve(argv[1], source) || !FILES_Resolve(argv[2], destination))
  {
    return false;
  }

  if (FS_Open(destination, &file) && file.IsDirectory && strcmp(source, destination) != 0)
  {
    char directory[FS_MAX_PATH];
    strcpy(directory, destination);
    if (!FS_ResolvePath(directory, GetFileName(source), destination))
    {
      eprintf("%s: the path is too long\n", argv[2]);
      return false;
    }
  }

  // very important for mv, which could delete it
  if (strcmp(source, destination) == 0)
  {
    eprintf("%s: is the same file\n", argv[1]);
    return false;
  }
  return true;
}

static bool Copy(char **argv, const char *source, const char *destination)
{
  FAT_File file;
  if (!FILES_OpenRegular(source, &file))
  {
    return false;
  }

  char *data = ReadWholeFile(argv[1], &file, 0);
  if (data == NULL)
  {
    return false;
  }
  bool result = CheckStatus(argv[2], FS_WriteFile(destination, data, file.Size));
  kfree(data);
  return result;
}

void FILES_cp(int argc, char **argv)
{
  char source[FS_MAX_PATH], destination[FS_MAX_PATH];
  FAT_File file;
  bool isRecursive = IsRecursive(argc, argv);

  if (isRecursive)
  {
    argc--;
    argv++; // the paths are the first ones again
  }
  if (argc < 3)
  {
    eprintf("Usage: cp -r <from> <to>\n");
    return;
  }
  if (!ResolveBoth(argv, source, destination))
  {
    return;
  }

  if (!FS_Open(source, &file) || !file.IsDirectory)
  {
    Copy(argv, source, destination);
  }
  else if (isRecursive)
  {
    CheckStatus(argv[2], TREE_Copy(source, destination));
  }
  else
  {
    eprintf("%s: is a directory; use cp -r to copy it\n", argv[1]);
  }
}

void FILES_mv(int argc, char **argv)
{
  (void)argc;
  char source[FS_MAX_PATH], destination[FS_MAX_PATH];
  FAT_File file;

  if (!ResolveBoth(argv, source, destination))
  {
    return;
  }
  if (ContainsCurrentDirectory(source))
  {
    eprintf("%s: the current directory is in it\n", argv[1]);
    return;
  }

  // a file replaces another one, and then its contents have to be written
  bool isReplaced = FS_Open(destination, &file) && !file.IsDirectory &&
                    FS_Open(source, &file) && !file.IsDirectory;
  if (!isReplaced)
  {
    CheckStatus(argv[1], FS_Rename(source, destination));
  }
  else if (Copy(argv, source, destination))
  {
    CheckStatus(argv[1], FS_Remove(source));
  }
}

void FILES_df(int argc, char **argv)
{
  (void)argc, (void)argv;
  uint32_t freeSpace, total;
  if (!FS_GetSpace(&freeSpace, &total))
  {
    eprintf("df: read error\n");
    return;
  }

  uint32_t used = total - freeSpace;
  cprintf(COLOR_MUTED, "      Size       Used       Free\n");
  printf("%7lu KB %7lu KB %7lu KB", total, used, freeSpace);
  cprintf(COLOR_MUTED, "   %llu%% used\n", (total > 0) ? (unsigned long long)used * 100 / total : 0);
}
