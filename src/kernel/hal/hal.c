#include "hal.h"
#include <arch/i686/gdt.h>
#include <arch/i686/idt.h>
#include <arch/i686/irq.h>
#include <arch/i686/isr.h>
#include <arch/i686/paging.h>
#include <arch/i686/power.h>

void HAL_Initialize(void)
{
  i686_GDT_Initialize();
  i686_IDT_Initialize();
  i686_ISR_Initialize();
  i686_Paging_Initialize();
  i686_IRQ_Initialize();
}

void HAL_Reboot(void)
{
  i686_Reboot();
}

void HAL_PowerOff(void)
{
  i686_PowerOff();
}
