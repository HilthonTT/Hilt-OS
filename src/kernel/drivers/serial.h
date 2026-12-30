#pragma once

// First serial port, used as a debug log: everything printed goes there as well.

void SERIAL_Initialize(void);
void SERIAL_PutChar(char c);
