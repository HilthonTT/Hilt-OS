#pragma once

#include <stdint.h>

#define i686_GDT_CODE_SEGMENT 0x08
#define i686_GDT_DATA_SEGMENT 0x10

// The lowest bits are the privilege level: ring 3
#define i686_GDT_USER_CODE_SEGMENT (0x18 | 3)
#define i686_GDT_USER_DATA_SEGMENT (0x20 | 3)

#define i686_GDT_TSS_SEGMENT 0x28

void i686_GDT_Initialize(void);

// Sets the stack used by interrupts which occur in ring 3
void __attribute__((cdecl)) i686_GDT_SetKernelStack(uint32_t esp);
