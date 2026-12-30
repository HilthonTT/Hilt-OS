#pragma once

#include <stdint.h>

// Saves the state of the current thread in its stack, and continues the one which has
// the other stack
void __attribute__((cdecl)) i686_SwitchStack(uint32_t *oldEspOut, uint32_t newEsp);

// Prepares the stack of a new thread, for i686_SwitchStack. The function must not return.
uint32_t i686_PrepareStack(uint32_t top, void (*entry)(void));
