#pragma once
#include <stdarg.h>

// Receives the formatted output, one character at a time
typedef void (*FormatOutput)(char c, void *context);

// The formatting engine behind printf().
//
//   %[-][0][width][hh|h|l|ll]specifier
//
// Supported specifiers: c s d i u x X p o %
void FormatV(FormatOutput output, void *context, const char *fmt, va_list args);
