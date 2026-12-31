#pragma once
#include <drivers/console/console.h>
#include <stdbool.h>
#include <stddef.h>

// Output goes to the console and to the serial port

void putc(char c);
void putcUncaptured(char c);
void puts(const char *str);
void printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Same as printf, but in a different color
void cprintf(Color color, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

// Prints an error message, which is never captured
void eprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Messages about what the kernel does, for the serial port and the dmesg command
void dprintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Formats to a string; it is cut if it doesn't fit
void snprintf(char *buffer, size_t size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

// Stores the output in a buffer instead of printing it. StopCapture returns its
// length, which is bigger than the buffer if it didn't fit.
void StartCapture(char *buffer, size_t size);
size_t StopCapture(void);
bool IsCapturing(void);
