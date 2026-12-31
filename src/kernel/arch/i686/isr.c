#include "isr.h"
#include "gdt.h"
#include "idt.h"
#include "io.h"
#include "paging.h"
#include <core/arrays.h>
#include <drivers/console/console.h>
#include <process/process.h>
#include <process/thread.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/syscall.h>

#define EXCEPTION_PAGE_FAULT 14
#define TIMER_INTERRUPT 0x20

static ISRHandler g_ISRHandlers[IDT_ENTRY_COUNT];

// defined in isr.asm
extern void *const i686_ISR_EntryPoints[IDT_ENTRY_COUNT];

static const char *const g_Exceptions[32] = {
    [0] = "Divide by zero error",
    [1] = "Debug",
    [2] = "Non-maskable Interrupt",
    [3] = "Breakpoint",
    [4] = "Overflow",
    [5] = "Bound Range Exceeded",
    [6] = "Invalid Opcode",
    [7] = "Device Not Available",
    [8] = "Double Fault",
    [9] = "Coprocessor Segment Overrun",
    [10] = "Invalid TSS",
    [11] = "Segment Not Present",
    [12] = "Stack-Segment Fault",
    [13] = "General Protection Fault",
    [14] = "Page Fault",
    [16] = "x87 Floating-Point Exception",
    [17] = "Alignment Check",
    [18] = "Machine Check",
    [19] = "SIMD Floating-Point Exception",
    [20] = "Virtualization Exception",
    [21] = "Control Protection Exception",
    [28] = "Hypervisor Injection Exception",
    [29] = "VMM Communication Exception",
    [30] = "Security Exception",
};

void i686_ISR_Initialize(void)
{
  for (int i = 0; i < IDT_ENTRY_COUNT; i++)
  {
    i686_IDT_SetGate(i, i686_ISR_EntryPoints[i], i686_GDT_CODE_SEGMENT,
                     IDT_FLAG_PRESENT | IDT_FLAG_RING0 | IDT_FLAG_GATE_32BIT_INT);
  }

  // the only one that programs can call
  i686_IDT_SetGate(SYSCALL_INTERRUPT, i686_ISR_EntryPoints[SYSCALL_INTERRUPT], i686_GDT_CODE_SEGMENT,
                   IDT_FLAG_PRESENT | IDT_FLAG_RING3 | IDT_FLAG_GATE_32BIT_INT);
}

static void __attribute__((noreturn)) UnhandledException(const Registers *regs)
{
  const char *name = g_Exceptions[regs->interrupt];
  if (name == NULL)
  {
    name = "Reserved exception";
  }

  if (i686_ISR_IsFromUser(regs))
  {
    PROCESS_Crash(name, regs->eip); // only the program has to stop
  }

  // The CPU doesn't push esp and ss, because it was already in ring 0.
  // Before the interrupt, the stack ended where they would have been.
  uint32_t esp = (uint32_t)&regs->esp;

  CONSOLE_RestoreDriver(); // the desktop can't draw anymore
  StopCapture((Capture){0});
  printf("\n");
  CONSOLE_SetColor(CONSOLE_COLOR(COLOR_STRONG, COLOR_ERROR));
  printf(" KERNEL PANIC ");
  CONSOLE_SetColor(CONSOLE_DEFAULT_COLOR);
  cprintf(COLOR_STRONG, "  %s", name);
  cprintf(COLOR_MUTED, " (exception %u, error code %lx)\n\n", (unsigned)regs->interrupt, regs->error);

  printf("  eax %08lx   ebx %08lx   ecx %08lx   edx %08lx\n", regs->eax, regs->ebx, regs->ecx, regs->edx);
  printf("  esi %08lx   edi %08lx   ebp %08lx   esp %08lx\n", regs->esi, regs->edi, regs->ebp, (unsigned long)esp);
  printf("  eip %08lx   efl %08lx   cs  %08lx   ds  %08lx\n\n", regs->eip, regs->eflags, regs->cs, regs->ds);

  if (regs->interrupt == EXCEPTION_PAGE_FAULT)
  {
    printf("  invalid address %08lx\n\n", i686_Paging_GetFaultAddress());
  }

  cprintf(COLOR_MUTED, "The system has been halted. Restart the computer to continue.\n");
  CONSOLE_ShowCursor(false);
  i686_Panic();
}

// called from isr.asm
void __attribute__((cdecl)) i686_ISR_Handler(Registers *regs)
{
  if (g_ISRHandlers[regs->interrupt] != NULL)
  {
    g_ISRHandlers[regs->interrupt](regs);
  }
  else if (regs->interrupt >= SIZE(g_Exceptions))
  {
    printf("Unhandled interrupt %u!\n", (unsigned)regs->interrupt);
  }
  else
  {
    UnhandledException(regs);
  }

  // The interrupt was completely handled, so this is a good moment to stop the program,
  // or to let the others run
  if (i686_ISR_IsFromUser(regs))
  {
    if (regs->interrupt == TIMER_INTERRUPT)
    {
      THREAD_GetProcess()->ProcessorTime++;
      THREAD_Preempt(); // it's the turn of the others
    }
    PROCESS_StopIfRequested();
  }
}

bool i686_ISR_IsFromUser(const Registers *regs)
{
  return (regs->cs & 3) == 3;
}

void i686_ISR_RegisterHandler(int interrupt, ISRHandler handler)
{
  g_ISRHandlers[interrupt] = handler;
}
