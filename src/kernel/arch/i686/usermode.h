#pragma once

#include <stdint.h>

// Continues in ring 3. It returns when i686_LeaveUserMode is called, with its result.
int __attribute__((cdecl)) i686_EnterUserMode(uint32_t eip, uint32_t esp);

// Can be called from an interrupt handler, which doesn't continue
void __attribute__((cdecl, noreturn)) i686_LeaveUserMode(int result);
