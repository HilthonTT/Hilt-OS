#include "pit.h"
#include "speaker.h"
#include <arch/i686/io.h>
#include <arch/i686/irq.h>
#include <process/thread.h>

#define PIT_CHANNEL0_PORT 0x40
#define PIT_COMMAND_PORT 0x43
#define PIT_CMD_CHANNEL0_RATE_GENERATOR 0x34 // channel 0, low byte then high byte, mode 2
#define TICKS_PER_SECOND 1000 // one tick is one millisecond

static volatile uint64_t g_Ticks = 0;

static void PIT_HandleInterrupt(Registers *regs)
{
  (void)regs;
  g_Ticks++;
  SPEAKER_HandleTick();
}

void PIT_Initialize(void)
{
  uint16_t divisor = PIT_BASE_FREQUENCY / TICKS_PER_SECOND;

  i686_outb(PIT_COMMAND_PORT, PIT_CMD_CHANNEL0_RATE_GENERATOR);
  i686_outb(PIT_CHANNEL0_PORT, divisor & 0xFF);
  i686_outb(PIT_CHANNEL0_PORT, divisor >> 8);

  i686_IRQ_RegisterHandler(IRQ_TIMER, PIT_HandleInterrupt);
}

uint64_t PIT_GetMilliseconds(void)
{
  // reading a 64-bit number takes two instructions
  uint32_t flags = i686_DisableInterrupts();
  uint64_t ticks = g_Ticks;
  i686_RestoreInterrupts(flags);

  return ticks;
}

void PIT_Sleep(uint32_t milliseconds)
{
  uint64_t end = PIT_GetMilliseconds() + milliseconds;

  while (PIT_GetMilliseconds() < end)
  {
    THREAD_Wait();
  }
}
