#include "disk.h"
#include "memdetect.h"
#include "stdio.h"
#include "video.h"
#include <boot/bootparams.h>
#include <fat/fat.h>

#define KERNEL_PATH "/kernel.bin"
#define KERNEL_MAX_SIZE (RAMDISK_LOAD_ADDR - KERNEL_LOAD_ADDR)
#define RAMDISK_PATH "/initrd.img"
#define RAMDISK_MAX_SIZE 0x00400000

typedef void __attribute__((cdecl)) (*KernelEntry)(const BootParams *params);

// The kernel makes its own copy, before it reuses this memory
static BootParams g_BootParams;

// static, to keep them off our small stack
static DISK g_Disk;
static FAT_Volume g_Volume;
static FAT_File g_File;

static bool LoadFile(const char *path, uint32_t address, uint32_t maxSize)
{
  printf("Loading %s...\n", path);

  if (!FAT_Open(&g_Volume, path, &g_File) || g_File.IsDirectory)
  {
    printf("%s not found!\n", path);
    return false;
  }

  if (g_File.Size == 0 || g_File.Size > maxSize)
  {
    printf("%s has an invalid size: %u bytes!\n", path, (unsigned)g_File.Size);
    return false;
  }

  if (FAT_Read(&g_File, g_File.Size, (void *)address) != g_File.Size)
  {
    printf("Failed to read %s!\n", path);
    return false;
  }

  return true;
}

// Returns only if something went wrong; the caller halts
void __attribute__((cdecl)) Stage2Main(uint32_t bootDrive, uint32_t partitionLba)
{
  clrscr();

  if (!DISK_Initialize(&g_Disk, bootDrive, partitionLba))
  {
    printf("Disk init error!\n");
    return;
  }

  if (!FAT_Mount(&g_Volume, DISK_ReadSectors, &g_Disk))
  {
    printf("FAT init error!\n");
    return;
  }

  if (!Memory_Detect(&g_BootParams))
  {
    printf("Memory detection failed!\n");
    return;
  }

  if (!LoadFile(KERNEL_PATH, KERNEL_LOAD_ADDR, KERNEL_MAX_SIZE) ||
      !LoadFile(RAMDISK_PATH, RAMDISK_LOAD_ADDR, RAMDISK_MAX_SIZE))
  {
    return;
  }

  g_BootParams.Magic = BOOT_MAGIC;
  g_BootParams.BootDrive = bootDrive;
  g_BootParams.RamdiskAddress = RAMDISK_LOAD_ADDR;
  g_BootParams.RamdiskSize = g_File.Size;

  // from here on, printf() can't be seen
  VIDEO_Initialize(&g_BootParams.Framebuffer);

  KernelEntry kernelEntry = (KernelEntry)KERNEL_LOAD_ADDR;
  kernelEntry(&g_BootParams);
}
