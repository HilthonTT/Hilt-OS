#pragma once

#include <stdint.h>

// Programmable interval timer: keeps track of time

void PIT_Initialize(void);
uint64_t PIT_GetMilliseconds(void); // since boot
void PIT_Sleep(uint32_t milliseconds);
