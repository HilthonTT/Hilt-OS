#pragma once

#include <stdbool.h>

// Evaluates an expression with integers, + - * / % and parentheses. Numbers can
// be hexadecimal, like 0xFF. Returns NULL, or an error message.
const char *CALCULATOR_Evaluate(const char *expression, long long *resultOut);
