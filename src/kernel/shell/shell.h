#pragma once

#define SHELL_MAX_LINE 128 // including the null terminator

#define PROGRAMS_DIRECTORY "/bin"

// Interactive command line; never returns
void __attribute__((noreturn)) SHELL_Run(void);

void SHELL_PrintHistory(void);
