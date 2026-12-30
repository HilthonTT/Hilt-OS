#pragma once

#include "filesystem.h"

// Operations with files, or with directories and everything in them. The paths must be
// absolute.

// Finds a name for something new in a directory: this one or, if it is used, with a number.
// False if there isn't any, or if the path is too long.
bool TREE_FindFreePath(const char *directory, const char *name, char pathOut[FS_MAX_PATH]);

// There must not be anything at the destination. If it fails, nothing stays there.
FAT_Status TREE_Copy(const char *path, const char *newPath);

FAT_Status TREE_Remove(const char *path);
