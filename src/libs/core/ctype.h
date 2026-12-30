#pragma once

// The signatures match the standard library, so that code using this header can
// also be built for the host.

int islower(int chr);
int isupper(int chr);
int isalpha(int chr);
int isdigit(int chr);
int isspace(int chr);
int isprint(int chr);
int toupper(int chr);
int tolower(int chr);
