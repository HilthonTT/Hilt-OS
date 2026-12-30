#pragma once

#include <stdint.h>

// Continues in ring 3. From then on, the kernel stack of this thread is only used by
// interrupts, which start again at its top.
void __attribute__((cdecl, noreturn)) i686_EnterUserMode(uint32_t eip, uint32_t esp);
