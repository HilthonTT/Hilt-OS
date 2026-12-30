#include "serial.h"
#include <arch/i686/io.h>
#include <stdbool.h>

#define COM1 0x3F8
#define REG_DATA (COM1 + 0)
#define REG_INTERRUPT_ENABLE (COM1 + 1)
#define REG_FIFO_CONTROL (COM1 + 2)
#define REG_LINE_CONTROL (COM1 + 3)
#define REG_MODEM_CONTROL (COM1 + 4)
#define REG_LINE_STATUS (COM1 + 5)
#define REG_SCRATCH (COM1 + 7)

#define LINE_CONTROL_8N1 0x03
#define LINE_CONTROL_DIVISOR_LATCH 0x80
#define LINE_STATUS_TRANSMIT_EMPTY 0x20
#define DIVISOR_115200_BAUD 1

static bool g_Present = false;

void SERIAL_Initialize(void)
{
  // a missing port doesn't remember what we write to it
  i686_outb(REG_SCRATCH, 0xA5);
  if (i686_inb(REG_SCRATCH) != 0xA5)
  {
    return;
  }

  i686_outb(REG_INTERRUPT_ENABLE, 0);
  i686_outb(REG_LINE_CONTROL, LINE_CONTROL_DIVISOR_LATCH);
  i686_outb(REG_DATA, DIVISOR_115200_BAUD);
  i686_outb(REG_INTERRUPT_ENABLE, 0); // high byte of the divisor
  i686_outb(REG_LINE_CONTROL, LINE_CONTROL_8N1);
  i686_outb(REG_FIFO_CONTROL, 0x07);  // enable and clear the FIFOs
  i686_outb(REG_MODEM_CONTROL, 0x03); // data terminal ready, request to send

  g_Present = true;
}

static void SERIAL_Write(char c)
{
  while (!(i686_inb(REG_LINE_STATUS) & LINE_STATUS_TRANSMIT_EMPTY))
  {
  }
  i686_outb(REG_DATA, c);
}

void SERIAL_PutChar(char c)
{
  if (!g_Present)
  {
    return;
  }

  if (c == '\n')
  {
    SERIAL_Write('\r');
  }
  SERIAL_Write(c);
}
