#pragma once

// Shared by fat.c and fat_write.c

#include "fat.h"
#include <stddef.h>

#define NO_SECTOR 0xFFFFFFFF
#define FIRST_DATA_CLUSTER 2
#define SHORT_NAME_BASE 8
#define SHORT_NAME_EXTENSION 3
#define SHORT_NAME_SIZE (SHORT_NAME_BASE + SHORT_NAME_EXTENSION)

#define ENTRY_END 0x00     // no more entries in this directory
#define ENTRY_DELETED 0xE5 // unused entry

// Reads a little endian value from the file allocation table. The sector which
// contains its last byte stays in the cache.
bool FAT_ReadTable(FAT_Volume *volume, uint32_t offset, uint32_t size, uint32_t *valueOut);

bool FAT_IsDataCluster(const FAT_Volume *volume, uint32_t cluster);
bool FAT_NextCluster(FAT_Volume *volume, uint32_t cluster, uint32_t *nextOut);
void FAT_OpenCluster(FAT_Volume *volume, uint32_t cluster, bool isDirectory, uint32_t size, FAT_File *fileOut);

// Is it a file or a directory?
bool FAT_IsUsedEntry(const FAT_DirectoryEntry *entry);
uint32_t FAT_GetEntryCluster(const FAT_Volume *volume, const FAT_DirectoryEntry *entry);

// Converts "kernel.bin" to "KERNEL  BIN"; false if it isn't a valid 8.3 name
bool FAT_ToShortName(const char *name, size_t length, uint8_t shortNameOut[SHORT_NAME_SIZE]);
