#pragma once

#include "isr.h"

#define IRQ_COUNT 16
#define IRQ_TIMER 0
#define IRQ_KEYBOARD 1
#define IRQ_CASCADE 2 // the second interrupt controller, for the IRQs from 8 to 15
#define IRQ_MOUSE 12

typedef void (*IRQHandler)(Registers *regs);

void i686_IRQ_Initialize(void);
// Also enables the IRQ line
void i686_IRQ_RegisterHandler(int irq, IRQHandler handler);
