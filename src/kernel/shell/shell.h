#pragma once

#define SHELL_MAX_LINE 128 // including the null terminator

#define PROGRAMS_DIRECTORY "/bin"

// If it exists, the shell runs it when the system starts
#define SHELL_STARTUP_SCRIPT "/startup.txt"

// Interactive command line; never returns
void __attribute__((noreturn)) SHELL_Run(void);

void SHELL_PrintHistory(void);

// Runs each line of a text file as a command, except the ones which begin with '#'
void SHELL_RunScript(const char *path);
