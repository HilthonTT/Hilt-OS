#pragma once

// The calendar. Months and days start at 1.

int DATE_GetDaysInMonth(int year, int month);
int DATE_GetDayOfWeek(int year, int month, int day); // 0 is Monday
