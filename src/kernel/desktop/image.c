#include "image.h"
#include "jpeg.h"
#include <core/string.h>
#include <fs/filesystem.h>
#include <mm/heap.h>
#include <stddef.h>

bool IMAGE_IsSupported(const char *name)
{
  size_t length = strlen(name);
  return (length > 4 && strcmp(&name[length - 4], ".jpg") == 0) || (length > 5 && strcmp(&name[length - 5], ".jpeg") == 0);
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
  int width, height;
  if (data != NULL && FAT_Read(&file, file.Size, data) == file.Size && JPEG_GetSize(data, file.Size, &width, &height))
  {
    imageOut->Width = isPreview ? JPEG_Reduce(width) : width;
    imageOut->Height = isPreview ? JPEG_Reduce(height) : height;
    imageOut->Pixels = kmalloc(imageOut->Width * imageOut->Height * sizeof(uint32_t));
    if (imageOut->Pixels != NULL && !JPEG_Decode(data, file.Size, isPreview, imageOut->Pixels))
    {
      IMAGE_Free(imageOut);
    }
  }
  kfree(data);
  return imageOut->Pixels != NULL;
}

void IMAGE_Free(Image *image)
{
  kfree(image->Pixels);
  image->Pixels = NULL;
}
