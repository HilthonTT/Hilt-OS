#pragma once

// The contract between the stage 2 bootloader and the kernel.

#include <stdint.h>

#define BOOT_MAGIC 0x534F424E // "NBOS"
#define BOOT_MAX_MEMORY_REGIONS 32

// Physical memory layout above 1 MB
#define KERNEL_LOAD_ADDR 0x00100000  // must match src/kernel/linker.ld
#define RAMDISK_LOAD_ADDR 0x00400000 // the kernel must end before this

typedef enum
{
  MEMORY_REGION_USABLE = 1,
  MEMORY_REGION_RESERVED = 2,
  MEMORY_REGION_ACPI_RECLAIMABLE = 3,
  MEMORY_REGION_ACPI_NVS = 4,
  MEMORY_REGION_BAD = 5,
} MemoryRegionType;

// Layout defined by the BIOS (INT 15h, EAX=E820h)
typedef struct
{
  uint64_t Begin;
  uint64_t Length;
  uint32_t Type; // MemoryRegionType
  uint32_t ExtendedAttributes;
} __attribute__((packed)) MemoryRegion;

typedef struct
{
  uint32_t Address; // 0 if the screen is in 80x25 text mode
  uint32_t Pitch;   // bytes per line
  uint32_t Width;
  uint32_t Height;
  uint8_t RedPosition;
  uint8_t GreenPosition;
  uint8_t BluePosition;
  uint32_t FontAddress; // 256 glyphs, 8x16 pixels, 1 bit per pixel
} FramebufferInfo;

typedef struct
{
  uint32_t Magic;
  uint32_t BootDrive;

  uint32_t MemoryRegionCount;
  MemoryRegion MemoryRegions[BOOT_MAX_MEMORY_REGIONS];

  uint32_t RamdiskAddress;
  uint32_t RamdiskSize;

  FramebufferInfo Framebuffer; // always 32 bits per pixel
} BootParams;
