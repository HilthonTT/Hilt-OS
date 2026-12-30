#pragma once

// Memory map while stage 2 is running:
//
// 0x00000000 - 0x000003FF - interrupt vector table
// 0x00000400 - 0x000004FF - BIOS data area
// 0x00000500 - 0x0000DFFF - stage 2 (at most, see linker.ld)
// 0x0000E000 - 0x0000FFEF - stack
// 0x00020000 - 0x0002FFFF - disk buffer
// 0x00030000 - 0x0007FFFF - free
// 0x00080000 - 0x0009FFFF - extended BIOS data area
// 0x000A0000 - 0x000C7FFF - video
// 0x000C8000 - 0x000FFFFF - BIOS
//
// The addresses above 1 MB are defined in boot/bootparams.h

// Aligned to 64 KB, because floppy DMA transfers can't cross a 64 KB boundary
#define MEMORY_DISK_BUFFER ((void *)0x00020000)
#define MEMORY_DISK_BUFFER_SIZE 0x00010000
