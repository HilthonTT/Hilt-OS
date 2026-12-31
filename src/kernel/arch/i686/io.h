#pragma once

#include <stdint.h>

void __attribute__((cdecl)) i686_outb(uint16_t port, uint8_t value);
void __attribute__((cdecl)) i686_outw(uint16_t port, uint16_t value);
void __attribute__((cdecl)) i686_outl(uint16_t port, uint32_t value);
uint8_t __attribute__((cdecl)) i686_inb(uint16_t port);
uint16_t __attribute__((cdecl)) i686_inw(uint16_t port);
uint32_t __attribute__((cdecl)) i686_inl(uint16_t port);

// Transfer many 16-bit values
void __attribute__((cdecl)) i686_ReadWords(uint16_t port, void *data, uint32_t count);
void __attribute__((cdecl)) i686_WriteWords(uint16_t port, const void *data, uint32_t count);

// Gives slow devices some time to process the previous command
void i686_iowait(void);

void __attribute__((cdecl)) i686_EnableInterrupts(void);

// Returns the previous state, which can be passed to i686_RestoreInterrupts()
uint32_t __attribute__((cdecl)) i686_DisableInterrupts(void);
void __attribute__((cdecl)) i686_RestoreInterrupts(uint32_t flags);

// Enables interrupts and sleeps until one occurs. To wait for something that an
// interrupt handler does, check for it with interrupts disabled before calling this.
void __attribute__((cdecl)) i686_WaitForInterrupt(void);

// Stops the CPU
void __attribute__((cdecl, noreturn)) i686_Panic(void);
