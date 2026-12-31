#include <core/date.h>
#include <hilt.h>

// Shows the calendar of a month

#define COLUMN_WIDTH 4 // also in the format of the days

static const char *const g_Months[] = {
    "January", "February", "March", "April", "May", "June",
    "July", "August", "September", "October", "November", "December"};

int main(int argc, char **argv)
{
  DateTime now = GetDate();
  int month = now.Month, year = now.Year;

  if ((argc > 1 && !ParseCount(argv[1], &month)) || (argc > 2 && !ParseCount(argv[2], &year)) ||
      month < 1 || month > 12 || year < 1583 || year > 9999) // before, the calendar was another one
  {
    printf("Usage: cal [month] [year], for example: cal 2 2028\n");
    return 1;
  }

  SetColor(COLOR_STRONG);
  printf("  %s %d\n", g_Months[month - 1], year);
  SetColor(COLOR_MUTED);
  printf("  Mo  Tu  We  Th  Fr  Sa  Su\n");

  int column = DATE_GetDayOfWeek(year, month, 1);
  int count = DATE_GetDaysInMonth(year, month);
  for (int i = 0; i < column * COLUMN_WIDTH; i++)
  {
    printf(" ");
  }
  for (int day = 1; day <= count; day++)
  {
    bool isToday = day == now.Day && month == now.Month && year == now.Year;
    SetColor(isToday ? COLOR_ACCENT : (column >= 5) ? COLOR_MUTED : COLOR_TEXT);
    printf("%4d", day);
    column = (column + 1) % 7;
    if (column == 0 || day == count)
    {
      printf("\n");
    }
  }
  return 0;
}
