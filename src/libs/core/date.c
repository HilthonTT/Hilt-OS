#include "date.h"
#include <stdbool.h>
#include <stdint.h>

int DATE_GetDaysInMonth(int year, int month)
{
  static const uint8_t days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  bool isLeap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
  return days[month - 1] + (month == 2 && isLeap);
}

// Sakamoto's algorithm
int DATE_GetDayOfWeek(int year, int month, int day)
{
  static const uint8_t offsets[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (month < 3)
  {
    year--;
  }
  return (year + year / 4 - year / 100 + year / 400 + offsets[month - 1] + day + 6) % 7;
}
