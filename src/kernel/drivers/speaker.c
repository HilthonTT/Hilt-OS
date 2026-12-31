#include "speaker.h"
#include "pit.h"
#include <arch/i686/io.h>

// The channel 2 of the timer makes the tone
#define PIT_CHANNEL2_PORT 0x42
#define PIT_COMMAND_PORT 0x43
#define PIT_CMD_CHANNEL2_SQUARE_WAVE 0xB6 // channel 2, low byte then high byte, mode 3

#define SPEAKER_PORT 0x61
#define SPEAKER_ENABLE 0x03 // connects the timer, and the speaker to it

static volatile uint32_t g_Remaining = 0; // milliseconds; 0 if it is silent

bool SPEAKER_Play(uint32_t frequency, uint32_t milliseconds)
{
  if (frequency < SPEAKER_MIN_FREQUENCY || frequency > SPEAKER_MAX_FREQUENCY || milliseconds == 0 ||
      milliseconds > SPEAKER_MAX_DURATION)
  {
    return false;
  }

  uint32_t divisor = PIT_BASE_FREQUENCY / frequency;
  uint32_t flags = i686_DisableInterrupts();

  i686_outb(PIT_COMMAND_PORT, PIT_CMD_CHANNEL2_SQUARE_WAVE);
  i686_outb(PIT_CHANNEL2_PORT, divisor & 0xFF);
  i686_outb(PIT_CHANNEL2_PORT, divisor >> 8);
  i686_outb(SPEAKER_PORT, i686_inb(SPEAKER_PORT) | SPEAKER_ENABLE);
  g_Remaining = milliseconds;

  i686_RestoreInterrupts(flags);
  return true;
}

void SPEAKER_HandleTick(void)
{
  if (g_Remaining > 0 && --g_Remaining == 0)
  {
    i686_outb(SPEAKER_PORT, i686_inb(SPEAKER_PORT) & ~SPEAKER_ENABLE);
  }
}
