#pragma once

// The log of the kernel: what dprintf prints. It goes to the serial port, and the last
// messages stay in memory for the dmesg command.

void LOG_PutChar(char c);

// Prints the messages which are still in memory
void LOG_Print(void);
