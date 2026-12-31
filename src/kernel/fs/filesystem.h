#pragma once

#include <fat/fat.h>
#include <stddef.h>

#define FS_MAX_PATH 256

// Label of the data partition; must match build_scripts/make_disk_image.sh
#define FS_DATA_LABEL "HILT DATA  "

// Mounts the ramdisk that the bootloader left in memory
bool FS_MountRamdisk(uint32_t ramdiskAddress, uint32_t ramdiskSize);

// Looks for our data partition in the hard disks, and mounts it. If there isn't
// any, it returns false and the file system which was mounted before stays.
bool FS_MountDisk(void);

// Are the files kept when the computer is turned off?
bool FS_IsPersistent(void);

const FAT_Volume *FS_GetVolume(void);

// In KB. It is only counted again after a change. False if it can't be read.
bool FS_GetSpace(uint32_t *freeOut, uint32_t *totalOut);

// The path must be absolute
bool FS_Open(const char *path, FAT_File *fileOut);

// These also need absolute paths. When they return, the changes are already on
// the disk (unless this is a ramdisk).
FAT_Status FS_WriteFile(const char *path, const void *data, uint32_t size);
FAT_Status FS_CreateDirectory(const char *path);
FAT_Status FS_Remove(const char *path);
FAT_Status FS_Rename(const char *path, const char *newPath); // also to another directory
const char *FS_GetErrorMessage(FAT_Status status);

// Increases every time that something changes
uint32_t FS_GetChangeCount(void);

// Combines a path with the directory it is relative to and removes any "." and
// ".." from it. False if the result is too long.
bool FS_ResolvePath(const char *directory, const char *path, char resolvedOut[FS_MAX_PATH]);
