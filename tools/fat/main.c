// Reads files and directories out of a FAT12/16/32 image.
//
// It is built from the same driver as the bootloader and the kernel, which makes
// it a convenient way to debug the driver.

#include <fat/fat.h>

#include <stdio.h>
#include <stdlib.h>

typedef struct
{
  FILE *File;
  uint32_t Offset; // first sector of the file system
} Image;

static bool Image_ReadSectors(void *context, uint32_t lba, uint32_t count, void *dataOut)
{
  Image *image = (Image *)context;

  if (fseek(image->File, ((long)image->Offset + lba) * FAT_SECTOR_SIZE, SEEK_SET) != 0)
  {
    return false;
  }
  return fread(dataOut, FAT_SECTOR_SIZE, count, image->File) == count;
}

static void PrintDirectory(FAT_File *directory)
{
  FAT_DirectoryEntry entry;
  while (FAT_ReadEntry(directory, &entry))
  {
    char name[FAT_NAME_SIZE];
    FAT_GetEntryName(&entry, name);

    if (entry.Attributes & FAT_ATTRIBUTE_DIRECTORY)
    {
      printf("%-12s      <DIR>\n", name);
    }
    else
    {
      printf("%-12s %10u\n", name, (unsigned)entry.Size);
    }
  }
}

static bool PrintFile(FAT_File *file)
{
  char buffer[4096];
  uint32_t read;

  while ((read = FAT_Read(file, sizeof(buffer), buffer)) > 0)
  {
    fwrite(buffer, 1, read, stdout);
  }

  return file->Position == file->Size;
}

int main(int argc, const char **argv)
{
  if (argc < 3)
  {
    fprintf(stderr, "Usage: %s <image> <path> [partition start sector]\n", argv[0]);
    return EXIT_FAILURE;
  }

  Image image = {
      .File = fopen(argv[1], "rb"),
      .Offset = (argc > 3) ? (uint32_t)strtoul(argv[3], NULL, 0) : 0,
  };
  if (image.File == NULL)
  {
    perror(argv[1]);
    return EXIT_FAILURE;
  }

  int result = EXIT_FAILURE;
  FAT_Volume volume;
  FAT_File file;

  if (!FAT_Mount(&volume, Image_ReadSectors, &image))
  {
    fprintf(stderr, "%s: not a FAT file system\n", argv[1]);
  }
  else if (!FAT_Open(&volume, argv[2], &file))
  {
    fprintf(stderr, "%s: not found\n", argv[2]);
  }
  else if (file.IsDirectory)
  {
    PrintDirectory(&file);
    result = EXIT_SUCCESS;
  }
  else if (PrintFile(&file))
  {
    result = EXIT_SUCCESS;
  }
  else
  {
    fprintf(stderr, "%s: read error\n", argv[2]);
  }

  fclose(image.File);
  return result;
}
