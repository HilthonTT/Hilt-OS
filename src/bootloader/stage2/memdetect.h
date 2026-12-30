#pragma once

#include <boot/bootparams.h>
#include <stdbool.h>

// Asks the BIOS for the physical memory map
bool Memory_Detect(BootParams *params);
