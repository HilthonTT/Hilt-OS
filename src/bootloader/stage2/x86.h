#pragma once
#include <boot/bootparams.h>
#include <stdbool.h>
#include <stdint.h>

#define cdecl __attribute__((cdecl))

typedef struct
{
  uint8_t Size;
  uint8_t _Reserved;
  uint16_t Count;
  uint16_t Offset;
  uint16_t Segment;
  uint64_t Lba;
} __attribute__((packed)) DiskAddressPacket;

void cdecl x86_outb(uint16_t port, uint8_t value);

// All the functions below call the BIOS, which can only access the first
// megabyte of memory. The bool functions return true on success.

bool cdecl x86_Disk_GetGeometry(uint8_t drive, uint16_t *sectorsOut, uint16_t *headsOut);
bool cdecl x86_Disk_Reset(uint8_t drive);
bool cdecl x86_Disk_Read(uint8_t drive,
                         uint16_t cylinder,
                         uint16_t sector,
                         uint16_t head,
                         uint8_t count,
                         void *lowerDataOut);
bool cdecl x86_Disk_HasExtensions(uint8_t drive);
bool cdecl x86_Disk_ExtendedRead(uint8_t drive, const DiskAddressPacket *packet);

bool cdecl x86_Memory_GetNextRegion(MemoryRegion *regionOut, uint32_t *continuationId);

bool cdecl x86_Video_GetVbeInfo(void *infoOut);
bool cdecl x86_Video_GetModeInfo(uint16_t mode, void *infoOut);
bool cdecl x86_Video_SetMode(uint16_t mode);
uint32_t cdecl x86_Video_GetFont(void);
