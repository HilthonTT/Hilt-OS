#include "power.h"
#include "io.h"
#include <core/arrays.h>
#include <stddef.h>

#define KBD_COMMAND_PORT 0x64
#define KBD_STATUS_INPUT_FULL 0x02
#define KBD_CMD_PULSE_RESET 0xFE

void i686_Reboot(void)
{
  i686_DisableInterrupts();

  // the keyboard controller is connected to the reset line of the CPU
  while (i686_inb(KBD_COMMAND_PORT) & KBD_STATUS_INPUT_FULL)
  {
  }
  i686_outb(KBD_COMMAND_PORT, KBD_CMD_PULSE_RESET);

  i686_Panic();
}

void i686_PowerOff(void)
{
  // On real hardware this requires an ACPI driver, but virtual machines have
  // the power management registers at well known ports
  static const struct
  {
    uint16_t Port;
    uint16_t Value;
  } methods[] = {
      {0x0604, 0x2000}, // QEMU
      {0xB004, 0x2000}, // Bochs
      {0x4004, 0x3400}, // VirtualBox
  };

  for (size_t i = 0; i < SIZE(methods); i++)
  {
    i686_outw(methods[i].Port, methods[i].Value);
  }
}
