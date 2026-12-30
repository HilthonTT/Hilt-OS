#include "switch.h"

// defined in switch_stack.asm
void i686_StartThread(void);

uint32_t i686_PrepareStack(uint32_t top, void (*entry)(void))
{
  uint32_t *stack = (uint32_t *)(top & ~15u);

  // what i686_SwitchStack takes from the stack
  *--stack = (uint32_t)i686_StartThread; // return address
  *--stack = 0;                          // ebp
  *--stack = (uint32_t)entry;            // ebx
  *--stack = 0;                          // esi
  *--stack = 0;                          // edi
  return (uint32_t)stack;
}
