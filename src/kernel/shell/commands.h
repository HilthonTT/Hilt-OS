#pragma once

#include <stdbool.h>

// Runs a command: argv[0] is its name. False if there is no such command.
bool COMMANDS_Execute(int argc, char **argv);

// Names of the commands, by index; NULL after the last one
const char *COMMANDS_GetName(int index);
