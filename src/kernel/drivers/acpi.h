#pragma once

// The tables of the BIOS which describe the computer. We only use them to turn it off: this
// needs some numbers which are different in each computer.

void ACPI_Initialize(void);

// Returns if it isn't possible
void ACPI_PowerOff(void);
