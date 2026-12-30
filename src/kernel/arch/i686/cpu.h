#pragma once

#define CPU_NAME_SIZE 49 // including the null terminator

// For example "Intel(R) Core(TM) i5..."
void CPU_GetName(char nameOut[CPU_NAME_SIZE]);
