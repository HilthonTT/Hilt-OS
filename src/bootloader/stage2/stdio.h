#pragma once

void clrscr(void);
void putc(char c);
void printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
