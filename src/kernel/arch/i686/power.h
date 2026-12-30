#pragma once

void __attribute__((noreturn)) i686_Reboot(void);

// Returns if powering off isn't supported on this machine
void i686_PowerOff(void);
