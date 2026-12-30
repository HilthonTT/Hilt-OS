#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct
{
  // in the reverse order they are pushed:
  uint32_t ds;                                         // data segment pushed by us
  uint32_t edi, esi, ebp, kernel_esp, ebx, edx, ecx, eax; // pusha
  uint32_t interrupt, error;                           // we push interrupt, error is pushed automatically (or our dummy)
  uint32_t eip, cs, eflags;                            // pushed automatically by CPU
  uint32_t esp, ss;                                    // pushed by CPU only when coming from another ring
} __attribute__((packed)) Registers;

typedef void (*ISRHandler)(Registers *regs);

void i686_ISR_Initialize(void);
void i686_ISR_RegisterHandler(int interrupt, ISRHandler handler);

// Did the interrupt occur while running a program?
bool i686_ISR_IsFromUser(const Registers *regs);
