#pragma once

#include <stdbool.h>

// Runs a command: argv[0] is its name. False if there is no such command.
bool COMMANDS_Execute(int argc, char **argv);

const char *COMMANDS_GetCurrentDirectory(void);
