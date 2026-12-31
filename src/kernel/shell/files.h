#pragma once

#include <fs/filesystem.h>

// Helpers for the commands which work with files. Paths are relative to the
// current directory. When something fails, they print an error and return false.

const char *FILES_GetCurrentDirectory(void);

// It could have been deleted or moved, for example with the file manager. Then, goes to the
// closest one which still exists.
void FILES_CheckCurrentDirectory(void);

// Gives the absolute path, in lower case
bool FILES_Resolve(const char *path, char resolvedOut[FS_MAX_PATH]);

bool FILES_Open(const char *path, FAT_File *fileOut);
bool FILES_OpenRegular(const char *path, FAT_File *fileOut);
bool FILES_OpenDirectory(const char *path, FAT_File *fileOut);

// Reads a whole file, and leaves some more space after it. The result must be freed; it is
// NULL if it fails. There is always place for a terminator.
char *FILES_ReadWhole(const char *path, FAT_File *file, size_t extraSpace);

// Appends data to a file, or replaces its contents
bool FILES_Write(const char *path, const char *data, size_t size, bool append);

// The commands
void FILES_ls(int argc, char **argv);
void FILES_tree(int argc, char **argv);
void FILES_cd(int argc, char **argv);
void FILES_pwd(int argc, char **argv);
void FILES_cat(int argc, char **argv);
void FILES_hexdump(int argc, char **argv);
void FILES_touch(int argc, char **argv);
void FILES_mkdir(int argc, char **argv);
void FILES_rm(int argc, char **argv);
void FILES_cp(int argc, char **argv);
void FILES_mv(int argc, char **argv);
void FILES_df(int argc, char **argv);
