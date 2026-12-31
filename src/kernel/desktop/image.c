#include "image.h"
#include "bmp.h"
#include "jpeg.h"
#include <core/arrays.h>
#include <core/string.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <stddef.h>
#include <stdio.h>

#define PREVIEW_STEP 8
#define MAX_NUMBER 999

bool IMAGE_IsSupported(const char *name)
{
  static const char *const extensions[] = {".jpg", ".jpeg", ".bmp"};
  size_t length = strlen(name);
  for (size_t i = 0; i < SIZE(extensions); i++)
  {
    size_t extensionLength = strlen(extensions[i]);
    if (length > extensionLength && strcmp(&name[length - extensionLength], extensions[i]) == 0)
    {
      return true;
    }
  }
  return false;
}

static bool Allocate(Image *image, int width, int height)
{
  image->Width = width;
  image->Height = height;
  image->Pixels = kmalloc(width * height * sizeof(uint32_t));
  return image->Pixels != NULL;
}

static void Decode(const uint8_t *data, size_t size, bool isPreview, Image *imageOut)
{
  int width, height;
  int step = isPreview ? PREVIEW_STEP : 1;

  if (BMP_GetSize(data, size, &width, &height))
  {
    if (Allocate(imageOut, BMP_Reduce(width, step), BMP_Reduce(height, step)))
    {
      BMP_Decode(data, step, imageOut->Pixels);
    }
  }
  else if (JPEG_GetSize(data, size, &width, &height))
  {
    if (Allocate(imageOut, isPreview ? JPEG_Reduce(width) : width, isPreview ? JPEG_Reduce(height) : height) &&
        !JPEG_Decode(data, size, isPreview, imageOut->Pixels))
    {
      IMAGE_Free(imageOut);
    }
  }
}

bool IMAGE_Load(const char *path, bool isPreview, Image *imageOut)
{
  FAT_File file;
  imageOut->Pixels = NULL;
  if (!FS_Open(path, &file) || file.IsDirectory || file.Size == 0)
  {
    return false;
  }

  uint8_t *data = kmalloc(file.Size);
  if (data != NULL && FAT_Read(&file, file.Size, data) == file.Size)
  {
    Decode(data, file.Size, isPreview, imageOut);
  }
  kfree(data);
  return imageOut->Pixels != NULL;
}

void IMAGE_Free(Image *image)
{
  kfree(image->Pixels);
  image->Pixels = NULL;
}

const char *IMAGE_SaveNew(const char *directory, const char *prefix, const uint32_t *pixels, int width, int height,
                          char *pathOut)
{
  FAT_File file;
  int number = 1;

  if (!FS_Open(directory, &file))
  {
    FAT_Status status = FS_CreateDirectory(directory);
    if (status != FAT_OK)
    {
      return FS_GetErrorMessage(status);
    }
  }
  do
  {
    if (number > MAX_NUMBER)
    {
      return "there are too many images";
    }
    snprintf(pathOut, FS_MAX_PATH, "%s/%s%d.bmp", directory, prefix, number++);
  } while (FS_Open(pathOut, &file));

  size_t size = BMP_GetFileSize(width, height);
  uint8_t *data = kmalloc(size);
  if (data == NULL)
  {
    return "not enough memory";
  }
  BMP_Encode(pixels, width, height, data);
  FAT_Status status = FS_WriteFile(pathOut, data, size);
  kfree(data);
  return (status == FAT_OK) ? NULL : FS_GetErrorMessage(status);
}
