#pragma once

#include <stdint.h>

// Programmable interval timer: keeps track of time

#define PIT_BASE_FREQUENCY 1193182 // Hz; it is divided by a 16-bit number

void PIT_Initialize(void);
uint64_t PIT_GetMilliseconds(void); // since boot
void PIT_Sleep(uint32_t milliseconds);
