#include "irq.h"
#include "i8259.h"
#include "io.h"
#include <core/arrays.h>
#include <stddef.h>
#include <stdio.h>

#define PIC_REMAP_OFFSET 0x20

static IRQHandler g_IRQHandlers[IRQ_COUNT];
static const PICDriver *g_Driver = NULL;

static void i686_IRQ_Handler(Registers *regs)
{
  int irq = regs->interrupt - PIC_REMAP_OFFSET;

  if (g_Driver->IsSpurious(irq))
  {
    return;
  }

  if (g_IRQHandlers[irq] != NULL)
  {
    // handle IRQ
    g_IRQHandlers[irq](regs);
  }
  else
  {
    printf("Unhandled IRQ %d...\n", irq);
  }

  // send EOI
  g_Driver->SendEndOfInterrupt(irq);
}

void i686_IRQ_Initialize(void)
{
  const PICDriver *drivers[] = {
      i8259_GetDriver(),
  };

  for (size_t i = 0; i < SIZE(drivers) && g_Driver == NULL; i++)
  {
    if (drivers[i]->Probe())
    {
      g_Driver = drivers[i];
    }
  }

  if (g_Driver == NULL)
  {
    printf("Warning: No PIC found!\n");
    return;
  }

  dprintf("Found %s.\n", g_Driver->Name);

  // this leaves all the IRQ lines disabled
  g_Driver->Initialize(PIC_REMAP_OFFSET, PIC_REMAP_OFFSET + 8, false);

  // register ISR handlers for each of the 16 irq lines
  for (int i = 0; i < IRQ_COUNT; i++)
  {
    i686_ISR_RegisterHandler(PIC_REMAP_OFFSET + i, i686_IRQ_Handler);
  }

  // enable interrupts
  i686_EnableInterrupts();
}

void i686_IRQ_RegisterHandler(int irq, IRQHandler handler)
{
  g_IRQHandlers[irq] = handler;

  if (g_Driver != NULL)
  {
    if (irq >= 8)
    {
      g_Driver->Unmask(IRQ_CASCADE);
    }
    g_Driver->Unmask(irq);
  }
}
