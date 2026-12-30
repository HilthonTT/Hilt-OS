#pragma once

#include <fat/fat.h>
#include <stddef.h>

#define FS_MAX_PATH 256

// Mounts the ramdisk that the bootloader left in memory
bool FS_Initialize(uint32_t ramdiskAddress, uint32_t ramdiskSize);

const FAT_Volume *FS_GetVolume(void);

// The path must be absolute
bool FS_Open(const char *path, FAT_File *fileOut);

// Combines a path with the directory it is relative to and removes any "." and
// ".." from it. False if the result is too long.
bool FS_ResolvePath(const char *directory, const char *path, char resolvedOut[FS_MAX_PATH]);
