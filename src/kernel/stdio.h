#pragma once
#include <stdint.h>

// Output goes to the console and to the serial port

void putc(char c);
void puts(const char *str);
void printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Same as printf, but in a different color
void cprintf(uint8_t color, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
