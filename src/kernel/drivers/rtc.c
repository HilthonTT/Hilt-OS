#include "rtc.h"
#include <arch/i686/io.h>
#include <core/memory.h>
#include <stdbool.h>

#define CMOS_INDEX_PORT 0x70
#define CMOS_DATA_PORT 0x71

#define REG_SECOND 0x00
#define REG_MINUTE 0x02
#define REG_HOUR 0x04
#define REG_DAY 0x07
#define REG_MONTH 0x08
#define REG_YEAR 0x09
#define REG_STATUS_A 0x0A
#define REG_STATUS_B 0x0B

#define STATUS_A_UPDATE_IN_PROGRESS 0x80
#define STATUS_B_24_HOUR 0x02
#define STATUS_B_BINARY 0x04
#define HOUR_PM 0x80

typedef struct
{
  uint8_t Second, Minute, Hour, Day, Month, Year;
} RawTime;

static uint8_t RTC_ReadRegister(uint8_t reg)
{
  i686_outb(CMOS_INDEX_PORT, reg);
  return i686_inb(CMOS_DATA_PORT);
}

static RawTime RTC_ReadRaw(void)
{
  while (RTC_ReadRegister(REG_STATUS_A) & STATUS_A_UPDATE_IN_PROGRESS)
  {
  }

  return (RawTime){
      .Second = RTC_ReadRegister(REG_SECOND),
      .Minute = RTC_ReadRegister(REG_MINUTE),
      .Hour = RTC_ReadRegister(REG_HOUR),
      .Day = RTC_ReadRegister(REG_DAY),
      .Month = RTC_ReadRegister(REG_MONTH),
      .Year = RTC_ReadRegister(REG_YEAR),
  };
}

static uint8_t RTC_Decode(uint8_t value, bool isBinary)
{
  return isBinary ? value : (value >> 4) * 10 + (value & 0x0F);
}

DateTime RTC_GetDateTime(void)
{
  // the clock may tick while we are reading it: read until we get the same twice
  RawTime raw = RTC_ReadRaw();
  RawTime previous;
  do
  {
    previous = raw;
    raw = RTC_ReadRaw();
  } while (memcmp(&raw, &previous, sizeof(raw)) != 0);

  uint8_t status = RTC_ReadRegister(REG_STATUS_B);
  bool isBinary = (status & STATUS_B_BINARY) != 0;

  uint8_t hour = RTC_Decode(raw.Hour & ~HOUR_PM, isBinary);
  if (!(status & STATUS_B_24_HOUR))
  {
    hour = hour % 12 + ((raw.Hour & HOUR_PM) ? 12 : 0);
  }

  return (DateTime){
      .Year = 2000 + RTC_Decode(raw.Year, isBinary),
      .Month = RTC_Decode(raw.Month, isBinary),
      .Day = RTC_Decode(raw.Day, isBinary),
      .Hour = hour,
      .Minute = RTC_Decode(raw.Minute, isBinary),
      .Second = RTC_Decode(raw.Second, isBinary),
  };
}
