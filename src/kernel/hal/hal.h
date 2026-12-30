#pragma once

// Sets up the CPU and the interrupt controller, and enables interrupts
void HAL_Initialize(void);

void __attribute__((noreturn)) HAL_Reboot(void);

// Returns if powering off isn't supported on this machine
void HAL_PowerOff(void);
