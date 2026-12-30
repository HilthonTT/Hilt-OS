#pragma once

#include <boot/bootparams.h>
#include <stdbool.h>

// Sets up the heap in the memory after the ramdisk. False if there isn't any.
bool MEMORY_Initialize(const BootParams *params);

uint64_t MEMORY_GetUsableSize(void);
void MEMORY_PrintMap(void);
