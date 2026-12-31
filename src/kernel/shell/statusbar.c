#include "statusbar.h"
#include <core/string.h>
#include <drivers/console/console.h>
#include <drivers/pit.h>
#include <drivers/rtc.h>
#include <stdio.h>
#include <version.h>

#define UPDATE_INTERVAL 1000 // milliseconds

static const char *const g_Months[] = {
    "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

void STATUSBAR_Update(void)
{
  static uint64_t nextUpdate = 0;

  if (CONSOLE_GetHeaderHeight() == 0)
  {
    return; // the desktop has its own clock
  }

  uint64_t now = PIT_GetMilliseconds();
  if (now < nextUpdate)
  {
    return;
  }
  nextUpdate = now + UPDATE_INTERVAL;

  DateTime time = RTC_GetDateTime();
  char text[32];
  snprintf(text, sizeof(text), "%u %s %u   %02u:%02u",
           time.Day, g_Months[(time.Month + 11) % 12], time.Year, time.Hour, time.Minute);

  int width = CONSOLE_GetDriver()->Width;
  int length = (int)strlen(text);
  CONSOLE_SetText(0, 0, width - length, OS_NAME, CONSOLE_COLOR(COLOR_ACCENT, COLOR_SURFACE));
  CONSOLE_SetText(width - length, 0, length, text, CONSOLE_COLOR(COLOR_TEXT, COLOR_SURFACE));
}
